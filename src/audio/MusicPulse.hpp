#pragma once

#include "AtlasMusic.hpp"

#include <Geode/Geode.hpp>

#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// Geometry Dash's own "pulse" value (the one its audio-pulse objects use, FMODAudioEngine::m_pulse1) for the music Atlas
// is playing, with lookahead so the glow is not late.
//
// Sources, best first:
//  1. Envelope: the track file is decoded once on a worker thread into one peak value per 10 ms (decode-only FMOD sound,
//     Sound::readData). Every frame the envelope is read at (playback position + compensation) and fed through GD's
//     formula (GdPulse). Works for Atlas' custom folder and for the file GD plays as menu music.
//  2. Fallback while the envelope is not ready / failed: GD menu music -> GD's own m_pulse1 (metering switched on while we
//     need it); custom folder -> a metering DSP on Atlas' channel group fed through GdPulse (live, so it cannot be early).
namespace atlas {
    // GD's smoothing exactly as FMODAudioEngine::updateMetering (bindings 2.2091 inline/FMODAudioEngine.cpp:284-306), one
    // step per rendered frame, starting from what enableMetering() sets (0.1, 0.1, 0).
    struct GdPulse {
        float p1 = 0.1f, p2 = 0.1f, p3 = 0.f;
        int counter = 0;
        void reset() { p1 = 0.1f; p2 = 0.1f; p3 = 0.f; counter = 0; }
        // rawPeak: average of the channel peaks (0..1); musicVolume: the divisor GD uses (its music volume); returns m_pulse1.
        float step(float rawPeak, float musicVolume);
    };

    class MusicPulse {
    public:
        enum class Mode { None, Envelope, GdMeter, DspMeter };

        MusicPulse() = default;
        ~MusicPulse();
        MusicPulse(MusicPulse const&) = delete;
        MusicPulse& operator=(MusicPulse const&) = delete;

        // Once per frame. Returns GD's pulse value (about 0.1 quiet .. 1.2 loud); only meaningful when mode() != None.
        float update(float dt);

        // Stops everything we started: worker threads, the metering DSP state, GD's metering (put back as it was).
        // Safe to call any time and repeatedly; update() starts again as needed.
        void shutdown();

        Mode mode() const { return m_mode; }

        static constexpr float kBinMs = 10.f;

    private:
        struct Envelope {
            std::vector<float> bins;            // written by the worker before state becomes 1
            std::atomic<int> state{0};          // 0 decoding, 1 ready, 2 failed
        };
        struct Job {
            std::string path;
            std::shared_ptr<Envelope> env;
            FMOD::Sound* sound = nullptr;       // created / released on the main thread, read on the worker
            std::thread th;
            std::atomic<bool> cancel{false};
        };

        static std::map<std::string, std::shared_ptr<Envelope>>& cache(); // shared by every instance (decoded once)
        std::shared_ptr<Envelope> envelopeFor(std::string const& path);
        void reapJobs(bool all);
        float latencyMs();
        float envelopePeak(Envelope const& e, float ms, bool loops) const;

        bool gdMeterOn();
        void gdMeterOff();
        bool dspMeterOn(FMOD::ChannelGroup* group);
        void dspMeterOff();

        Mode m_mode = Mode::None;
        GdPulse m_gd;
        std::vector<std::unique_ptr<Job>> m_jobs;

        // GD's own metering
        bool m_gdOwn = false;
        bool m_gdPrevMetering = false;
        bool m_mainTouched = false;
        bool m_mainPrevIn = false;

        // metering on Atlas' group (custom fallback)
        FMOD::ChannelGroup* m_meterGroup = nullptr;
        FMOD::DSP* m_meterDsp = nullptr;      // the group's head DSP (not owned)
        bool m_meterTouched = false;
        bool m_meterPrevIn = false;
        float m_retry = 0.f;

        float m_latency = -1.f;               // ms, cached
        float m_latencyTimer = 0.f;
        float m_dt = 0.016f;
        unsigned m_serial = 0;
        music::PulseKind m_kind = music::PulseKind::None;
    };
}
