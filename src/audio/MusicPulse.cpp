#include "MusicPulse.hpp"
#include "../data/Settings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

using namespace geode::prelude;

// Sources of every call used here:
//   bindings 2.2091 GeometryDash.bro: FMODAudioEngine::enableMetering / disableMetering / m_metering / m_pulse1..3 /
//   m_mainDSP / m_system (6861-6974), inline/FMODAudioEngine.cpp:109-117 and :284-306 (updateMetering).
//   bundled FMOD (geode610/loader/include/Geode/fmod): System::createStream / getDSPBufferSize / getSoftwareFormat (fmod.hpp
//   130-131, 75, 73), Sound::getFormat / getLength / getDefaults / readData (:214 :213 :203 :219), ChannelControl::getDSP
//   (:308), DSP::setMeteringEnabled / getMeteringEnabled / getMeteringInfo (:502-504), FMOD_OPENONLY (fmod_common.h:148),
//   FMOD_DSP_METERING_INFO (fmod_dsp.h:306), FMOD_CHANNELCONTROL_DSP_HEAD (fmod_common.h:600).
namespace atlas {
    namespace {
        constexpr size_t kMaxCache = 6;
        constexpr float kMaxLatencyMs = 250.f;
        constexpr float kLatencyRefresh = 5.f;
        constexpr float kRetrySeconds = 1.f;

        FMODAudioEngine* engine() {
            return FMODAudioEngine::get();
        }

        int bytesPerSample(FMOD_SOUND_FORMAT f) {
            switch (f) {
                case FMOD_SOUND_FORMAT_PCM8: return 1;
                case FMOD_SOUND_FORMAT_PCM16: return 2;
                case FMOD_SOUND_FORMAT_PCM24: return 3;
                case FMOD_SOUND_FORMAT_PCM32: return 4;
                case FMOD_SOUND_FORMAT_PCMFLOAT: return 4;
                default: return 0;
            }
        }

        float sampleAt(unsigned char const* p, FMOD_SOUND_FORMAT f) {
            switch (f) {
                case FMOD_SOUND_FORMAT_PCM8: return static_cast<float>(static_cast<int8_t>(p[0])) / 128.f;
                case FMOD_SOUND_FORMAT_PCM16: {
                    int16_t v;
                    std::memcpy(&v, p, 2);
                    return static_cast<float>(v) / 32768.f;
                }
                case FMOD_SOUND_FORMAT_PCM24: {
                    int32_t v = (static_cast<int32_t>(p[2]) << 24 | static_cast<int32_t>(p[1]) << 16 | static_cast<int32_t>(p[0]) << 8) >> 8;
                    return static_cast<float>(v) / 8388608.f;
                }
                case FMOD_SOUND_FORMAT_PCM32: {
                    int32_t v;
                    std::memcpy(&v, p, 4);
                    return static_cast<float>(static_cast<double>(v) / 2147483648.0);
                }
                case FMOD_SOUND_FORMAT_PCMFLOAT: {
                    float v;
                    std::memcpy(&v, p, 4);
                    return v;
                }
                default: return 0.f;
            }
        }

        // Worker thread: touches only its own Sound (readData) and the three pointers it was given.
        void decodeTask(FMOD::Sound* snd, int ch, FMOD_SOUND_FORMAT fmt, double binFrames, std::vector<float>* out,
                        std::atomic<int>* state, std::atomic<bool>* cancel) {
            int bps = bytesPerSample(fmt);
            size_t frameBytes = static_cast<size_t>(ch) * bps;
            constexpr unsigned kChunkFrames = 8192;
            std::vector<unsigned char> buf(kChunkFrames * frameBytes);
            std::vector<float> bins;
            float p0 = 0.f, p1 = 0.f;
            double pos = 0.0, edge = binFrames;
            bool any = false;
            for (;;) {
                if (cancel->load()) {
                    state->store(2);
                    return;
                }
                unsigned read = 0;
                auto r = snd->readData(buf.data(), static_cast<unsigned>(buf.size()), &read);
                size_t frames = read / frameBytes;
                for (size_t f = 0; f < frames; f++) {
                    auto const* p = buf.data() + f * frameBytes;
                    p0 = std::max(p0, std::fabs(sampleAt(p, fmt)));
                    if (ch >= 2) p1 = std::max(p1, std::fabs(sampleAt(p + bps, fmt)));
                    any = true;
                    pos += 1.0;
                    if (pos >= edge) {
                        // GD: (peak[0] + peak[1]) / 2 for two channels, peak[0] otherwise
                        bins.push_back(ch == 2 ? (p0 + p1) * 0.5f : p0);
                        p0 = p1 = 0.f;
                        edge += binFrames;
                        any = false;
                    }
                }
                if (r != FMOD_OK || read == 0) break; // FMOD_ERR_FILE_EOF at the end (or an error: keep what we have)
            }
            if (any) bins.push_back(ch == 2 ? (p0 + p1) * 0.5f : p0);
            if (bins.empty()) {
                state->store(2);
                return;
            }
            *out = std::move(bins);
            state->store(1);
        }
    }

    float GdPulse::step(float rawPeak, float musicVolume) {
        // Same statements, same order as FMODAudioEngine::updateMetering (inline/FMODAudioEngine.cpp:284-306).
        float peak = rawPeak;
        if (musicVolume > 0.f) peak /= musicVolume;
        peak += .1f;
        int c = counter;
        if (c < 3 || peak < p2 * 1.1f || (peak < p3 * .95f && p2 > p3 * .2f)) {
            peak = p2 * .93f;
        } else {
            p3 = peak;
            peak *= 1.1f;
            c = 0;
        }
        p1 = peak;
        if (peak <= .1f) p3 = 0.f;
        p2 = peak;
        counter = c + 1;
        return p1;
    }

    MusicPulse::~MusicPulse() {
        this->shutdown();
    }

    std::map<std::string, std::shared_ptr<MusicPulse::Envelope>>& MusicPulse::cache() {
        static std::map<std::string, std::shared_ptr<Envelope>> c;
        return c;
    }

    void MusicPulse::reapJobs(bool all) {
        for (auto it = m_jobs.begin(); it != m_jobs.end();) {
            auto& j = **it;
            if (all) j.cancel.store(true);
            if (all || j.env->state.load() != 0) {
                if (j.th.joinable()) j.th.join();
                if (j.sound) j.sound->release(); // created and released on this (main) thread
                it = m_jobs.erase(it);
            } else {
                ++it;
            }
        }
    }

    std::shared_ptr<MusicPulse::Envelope> MusicPulse::envelopeFor(std::string const& path) {
        auto& c = cache();
        auto it = c.find(path);
        if (it != c.end()) return it->second;

        // another track is wanted now: stop decoding the old one and forget its half-built entry
        for (auto& j : m_jobs) {
            if (j->env->state.load() == 0 && j->path != path) {
                j->cancel.store(true);
                c.erase(j->path);
            }
        }
        this->reapJobs(false);
        if (c.size() >= kMaxCache) {
            for (auto e = c.begin(); e != c.end(); ++e) {
                if (e->second->state.load() != 0 && e->first != path) {
                    c.erase(e);
                    break;
                }
            }
        }

        auto env = std::make_shared<Envelope>();
        c[path] = env;
        auto fm = engine();
        if (!fm || !fm->m_system) {
            env->state.store(2);
            return env;
        }
        // Decode-only sound: nothing is played, the mixer never sees it.
        FMOD::Sound* snd = nullptr;
        auto r = fm->m_system->createStream(path.c_str(), FMOD_OPENONLY | FMOD_2D, nullptr, &snd);
        if (r != FMOD_OK || !snd) {
            log::warn("Atlas pulse: createStream(FMOD_OPENONLY) failed (FMOD error {}) for {}", static_cast<int>(r), path);
            env->state.store(2);
            return env;
        }
        FMOD_SOUND_TYPE type{};
        FMOD_SOUND_FORMAT fmt{};
        int ch = 0, bits = 0;
        float freq = 0.f;
        snd->getFormat(&type, &fmt, &ch, &bits);
        snd->getDefaults(&freq, nullptr);
        if (ch < 1 || freq <= 0.f || bytesPerSample(fmt) == 0) {
            log::warn("Atlas pulse: unsupported format (channels {}, format {}) for {}", ch, static_cast<int>(fmt), path);
            snd->release();
            env->state.store(2);
            return env;
        }
        auto job = std::make_unique<Job>();
        job->path = path;
        job->env = env;
        job->sound = snd;
        double binFrames = static_cast<double>(freq) * kBinMs / 1000.0;
        job->th = std::thread(decodeTask, snd, ch, fmt, binFrames, &env->bins, &env->state, &job->cancel);
        m_jobs.push_back(std::move(job));
        return env;
    }

    // FMOD output latency in ms: DSP buffer length x number of buffers / sample rate (System::getDSPBufferSize).
    float MusicPulse::latencyMs() {
        m_latencyTimer -= m_dt;
        if (m_latency >= 0.f && m_latencyTimer > 0.f) return m_latency;
        m_latencyTimer = kLatencyRefresh;
        auto fm = engine();
        float ms = 0.f;
        if (fm && fm->m_system) {
            unsigned len = 0;
            int num = 0, rate = 0, raw = 0;
            FMOD_SPEAKERMODE mode{};
            if (fm->m_system->getDSPBufferSize(&len, &num) == FMOD_OK &&
                fm->m_system->getSoftwareFormat(&rate, &mode, &raw) == FMOD_OK && rate > 0) {
                ms = static_cast<float>(len) * static_cast<float>(num) * 1000.f / static_cast<float>(rate);
            }
        }
        m_latency = std::clamp(ms, 0.f, kMaxLatencyMs);
        return m_latency;
    }

    float MusicPulse::envelopePeak(Envelope const& e, float ms, bool loops) const {
        auto const& b = e.bins;
        auto n = static_cast<long>(b.size());
        if (n == 0) return 0.f;
        // window [ms - 10, ms + 10) centred on the lookahead point
        long lo = static_cast<long>(std::floor((ms - kBinMs) / kBinMs));
        long hi = static_cast<long>(std::floor((ms + kBinMs - 0.01f) / kBinMs));
        float peak = 0.f;
        for (long i = lo; i <= hi; i++) {
            long k = i;
            if (loops) k = ((i % n) + n) % n;
            else if (k < 0 || k >= n) continue;
            peak = std::max(peak, b[static_cast<size_t>(k)]);
        }
        return peak;
    }

    // ---- GD's own metering --------------------------------------------------------------------------------------------
    bool MusicPulse::gdMeterOn() {
        auto fm = engine();
        if (!fm) return false;
        if (!m_gdOwn) {
            m_gdPrevMetering = fm->m_metering;
            if (!fm->m_metering) fm->enableMetering(); // sets m_metering and m_pulse1/2/3 = 0.1 / 0.1 / 0
            m_gdOwn = true;
            // updateMetering reads the OUTPUT side (getMeteringInfo(nullptr, &info)): make sure it is being measured
            if (fm->m_mainDSP) {
                bool in = false, out = false;
                if (fm->m_mainDSP->getMeteringEnabled(&in, &out) == FMOD_OK && !out) {
                    if (fm->m_mainDSP->setMeteringEnabled(in, true) == FMOD_OK) {
                        m_mainTouched = true;
                        m_mainPrevIn = in;
                    }
                }
            }
        }
        // GD switches metering off itself when a level ends; a menu background that still needs it switches it on again
        if (!fm->m_metering) fm->enableMetering();
        return fm->m_metering;
    }

    void MusicPulse::gdMeterOff() {
        if (!m_gdOwn) return;
        auto fm = engine();
        if (fm) {
            // never under a level or the editor: their pulse objects need it, and may have started before we let go
            if (!m_gdPrevMetering && !PlayLayer::get() && !LevelEditorLayer::get()) fm->disableMetering();
            if (m_mainTouched && fm->m_mainDSP) fm->m_mainDSP->setMeteringEnabled(m_mainPrevIn, false);
        }
        m_gdOwn = false;
        m_mainTouched = false;
    }

    // ---- metering DSP on Atlas' own group (custom folder, until the envelope is ready) --------------------------------
    bool MusicPulse::dspMeterOn(FMOD::ChannelGroup* group) {
        if (m_meterDsp && m_meterGroup == group) return true;
        this->dspMeterOff();
        if (m_retry > 0.f || !group) return false;
        FMOD::DSP* head = nullptr;
        if (group->getDSP(FMOD_CHANNELCONTROL_DSP_HEAD, &head) != FMOD_OK || !head) {
            m_retry = kRetrySeconds;
            return false;
        }
        bool in = false, out = false;
        if (head->getMeteringEnabled(&in, &out) != FMOD_OK) {
            m_retry = kRetrySeconds;
            return false;
        }
        if (!out) {
            if (head->setMeteringEnabled(in, true) != FMOD_OK) {
                m_retry = kRetrySeconds;
                return false;
            }
            m_meterTouched = true;
            m_meterPrevIn = in;
        }
        m_meterDsp = head;
        m_meterGroup = group;
        return true;
    }

    void MusicPulse::dspMeterOff() {
        if (m_meterDsp && m_meterTouched) m_meterDsp->setMeteringEnabled(m_meterPrevIn, false); // error ignored: group may be gone
        m_meterDsp = nullptr;
        m_meterGroup = nullptr;
        m_meterTouched = false;
    }

    void MusicPulse::shutdown() {
        this->reapJobs(true);
        auto& c = cache();
        for (auto it = c.begin(); it != c.end();) {
            if (it->second->state.load() != 1) it = c.erase(it); // half-decoded / failed: try again next time
            else ++it;
        }
        this->gdMeterOff();
        this->dspMeterOff();
        m_gd.reset();
        m_mode = Mode::None;
        m_kind = music::PulseKind::None;
        m_serial = 0;
        m_retry = 0.f;
    }

    float MusicPulse::update(float dt) {
        m_dt = dt;
        if (m_retry > 0.f) m_retry -= dt;
        auto src = music::pulseSource();
        if (src.kind == music::PulseKind::None) {
            if (m_mode != Mode::None || m_kind != music::PulseKind::None || !m_jobs.empty() || m_gdOwn || m_meterDsp) this->shutdown();
            return 0.f;
        }
        this->reapJobs(false);
        if (src.kind != m_kind || src.serial != m_serial) {
            m_kind = src.kind;
            m_serial = src.serial;
            m_gd.reset();
        }

        // 1. envelope with lookahead
        if (!src.path.empty() && src.havePos) {
            auto env = this->envelopeFor(src.path);
            if (env && env->state.load() == 1) {
                this->gdMeterOff();
                this->dspMeterOff();
                float ms = static_cast<float>(src.posMs) + this->latencyMs() + static_cast<float>(settings::pulseOffsetMs());
                if (!src.loops) ms = std::max(0.f, ms);
                m_mode = Mode::Envelope;
                // the envelope is the raw file level, i.e. already "divided by the music volume": divisor 1
                return m_gd.step(this->envelopePeak(*env, ms, src.loops), 1.f);
            }
        }

        // 2. fallbacks
        if (src.kind == music::PulseKind::GD) {
            this->dspMeterOff();
            if (this->gdMeterOn()) {
                auto fm = engine();
                m_mode = Mode::GdMeter;
                return fm ? fm->m_pulse1 : 0.f;
            }
        } else {
            this->gdMeterOff();
            if (this->dspMeterOn(src.group)) {
                FMOD_DSP_METERING_INFO info{};
                if (m_meterDsp->getMeteringInfo(nullptr, &info) == FMOD_OK) {
                    float peak = info.numchannels == 2 ? (info.peaklevel[0] + info.peaklevel[1]) / 2.f : info.peaklevel[0];
                    m_mode = Mode::DspMeter;
                    return m_gd.step(peak, src.gain);
                }
                this->dspMeterOff();
                m_retry = kRetrySeconds;
            }
        }
        m_mode = Mode::None;
        return 0.f;
    }
}
