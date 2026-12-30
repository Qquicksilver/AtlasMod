#include "AtlasMusic.hpp"
#include "../data/Settings.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace geode::prelude;

// Approach copied from Mythril Recorder (bgm namespace: ensureGroup / start / apply / stop). FMOD / engine members used, all
// checked in bindings/2.2091/GeometryDash.bro and geode610 loader/include/Geode/fmod/fmod.hpp:
//   FMODAudioEngine::m_system (FMOD::System*, .bro:6973), m_musicVolume (float, :6963), m_backgroundMusicChannel
//   (FMOD::ChannelGroup*, :6972; setBackgroundMusicVolume sets its volume, inline/FMODAudioEngine.cpp:218; pauseAll-
//   Audio pauses it, :170). System::createChannelGroup (fmod.hpp:134), createStream (:131), createDSPByType,
//   playSound; ChannelControl::addDSP (:309) / removeDSP (:310) / setPaused (:270) / getPaused / getVolume (:273) /
//   setVolume / isPlaying (:288, Channel).
namespace atlas::music {
    namespace {
        constexpr float kMuffleHz = 650.f;
        constexpr float kOpenHz = 22000.f;

        struct Ticker : CCObject {
            void tick(float);
        };

        struct State {
            int users = 0;

            // Atlas' own channel
            FMOD::ChannelGroup* group = nullptr;
            FMOD::Sound* sound = nullptr;
            FMOD::Channel* channel = nullptr;
            FMOD::DSP* lowpass = nullptr;

            // custom folder playlist
            bool customActive = false;
            std::string folderInUse;
            std::vector<std::string> playlist; // UTF-8 paths, shuffled
            size_t next = 0;
            std::string current;
            unsigned serial = 0;                  // bumped whenever a track is (re)started

            // GD's own music handled while Atlas is open
            bool gdPaused = false;                // we paused m_backgroundMusicChannel
            FMOD::ChannelGroup* gdGroup = nullptr; // group our DSP / volume change lives on
            FMOD::DSP* gdLowpass = nullptr;
            bool gdVolumeChanged = false;

            Ticker* ticker = nullptr;
            bool ticking = false;
            bool warnedFmod = false;
        };

        State& st() {
            static State s;
            return s;
        }

        std::mt19937& rng() {
            static std::mt19937 gen{std::random_device{}()};
            return gen;
        }

        void warnOnce(char const* what, int err) {
            auto& s = st();
            if (s.warnedFmod) return;
            s.warnedFmod = true;
            log::warn("Atlas music: {} failed (FMOD error {}), music stays silent", what, err);
        }

        FMODAudioEngine* engine() {
            return FMODAudioEngine::get();
        }

        std::filesystem::path fromUtf8(std::string const& s) {
            return std::filesystem::path(std::u8string(reinterpret_cast<char8_t const*>(s.data()), s.size()));
        }

        std::string toUtf8(std::filesystem::path const& p) {
            auto u = p.u8string();
            return std::string(reinterpret_cast<char const*>(u.data()), u.size());
        }

        bool isAudio(std::filesystem::path const& p) {
            auto ext = toUtf8(p.extension());
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext == ".mp3" || ext == ".ogg" || ext == ".wav";
        }

        std::vector<std::string> scan(std::string const& folderUtf8) {
            std::vector<std::string> out;
            if (folderUtf8.empty()) return out;
            std::error_code ec;
            std::filesystem::directory_iterator it(fromUtf8(folderUtf8), ec);
            if (ec) return out;
            for (std::filesystem::directory_iterator end; it != end; it.increment(ec)) {
                if (ec) break;
                std::error_code fe;
                if (it->is_regular_file(fe) && !fe && isAudio(it->path())) out.push_back(toUtf8(it->path()));
            }
            std::sort(out.begin(), out.end());
            return out;
        }

        // The channel group Atlas' own track plays on. Re-created when FMOD invalidated it (device change / engine
        // restart); a failure is logged once. Like Mythril Recorder's bgm::ensureGroup.
        bool ensureGroup() {
            auto& s = st();
            auto fm = engine();
            if (!fm || !fm->m_system) {
                warnOnce("the FMOD engine isn't available", -1);
                return false;
            }
            if (s.group) {
                float v = 0.f;
                if (s.group->getVolume(&v) != FMOD_OK) {
                    // stale handle: everything created on it is gone with it
                    s.group = nullptr;
                    s.channel = nullptr;
                    s.sound = nullptr;
                    s.lowpass = nullptr;
                }
            }
            if (!s.group) {
                auto r = fm->m_system->createChannelGroup("atlas-music", &s.group);
                if (r != FMOD_OK) {
                    s.group = nullptr;
                    warnOnce("createChannelGroup", static_cast<int>(r));
                } else {
                    s.group->setVolume(1.f);
                }
            }
            return s.group != nullptr;
        }

        float settingVolume() {
            return std::clamp(settings::volume() / 100.f, 0.f, 1.f);
        }

        // ---- GD's own music (we never touch channel 0, playMusic or GD's volume setting) ----------------------------
        void gdPause(bool pause) {
            auto& s = st();
            auto fm = engine();
            if (pause) {
                if (s.gdPaused || !fm || !fm->m_backgroundMusicChannel) return;
                if (fm->m_backgroundMusicChannel->setPaused(true) == FMOD_OK) s.gdPaused = true;
            } else if (s.gdPaused) {
                s.gdPaused = false;
                if (fm && fm->m_backgroundMusicChannel) fm->m_backgroundMusicChannel->setPaused(false);
            }
        }

        // "Geometry Dash menu music" mode: lowpass on GD's music group + group volume scaled by the setting.
        void gdMuffle(bool active) {
            auto& s = st();
            auto fm = engine();
            if (!fm || !fm->m_system) active = false;
            if (active) {
                auto g = fm->m_backgroundMusicChannel;
                if (!g) return;
                if (s.gdGroup != g) { // group changed under us: forget the old handles
                    s.gdGroup = nullptr;
                    s.gdLowpass = nullptr;
                }
                if (!s.gdLowpass) {
                    FMOD::DSP* dsp = nullptr;
                    if (fm->m_system->createDSPByType(FMOD_DSP_TYPE_LOWPASS, &dsp) != FMOD_OK || !dsp) return;
                    if (g->addDSP(0, dsp) != FMOD_OK) {
                        dsp->release();
                        return;
                    }
                    s.gdLowpass = dsp;
                    s.gdGroup = g;
                }
                s.gdLowpass->setParameterFloat(FMOD_DSP_LOWPASS_CUTOFF, settings::muffle() ? kMuffleHz : kOpenHz);
                // GD's group normally runs at m_musicVolume, so the setting is relative to it
                g->setVolume(settingVolume() * fm->m_musicVolume);
                s.gdVolumeChanged = true;
            } else {
                if (s.gdGroup && fm && fm->m_backgroundMusicChannel == s.gdGroup) {
                    if (s.gdLowpass) {
                        s.gdGroup->removeDSP(s.gdLowpass);
                        s.gdLowpass->release();
                    }
                    if (s.gdVolumeChanged) s.gdGroup->setVolume(fm->m_musicVolume);
                }
                s.gdLowpass = nullptr; // (a stale group already dropped the DSP with it)
                s.gdGroup = nullptr;
                s.gdVolumeChanged = false;
            }
        }

        // ---- Atlas' own track ---------------------------------------------------------------------------------------
        void apply() {
            auto& s = st();
            auto fm = engine();
            if (!s.channel || !fm) return;
            float vol = settingVolume() * fm->m_musicVolume;
            s.channel->setVolume(vol);
            if (s.lowpass) s.lowpass->setParameterFloat(FMOD_DSP_LOWPASS_CUTOFF, settings::muffle() ? kMuffleHz : kOpenHz);
        }

        void stopTrack() {
            auto& s = st();
            if (s.channel) s.channel->stop();
            s.channel = nullptr;
            if (s.sound) s.sound->release();
            s.sound = nullptr;
            if (s.lowpass) s.lowpass->release();
            s.lowpass = nullptr;
        }

        void shuffle(State& s) {
            std::string last = s.current;
            std::shuffle(s.playlist.begin(), s.playlist.end(), rng());
            if (s.playlist.size() > 1 && s.playlist.front() == last) std::swap(s.playlist.front(), s.playlist.back());
            s.next = 0;
        }

        // Starts s.playlist[s.next]; returns false when nothing could be started.
        bool startTrack(std::string const& path) {
            auto& s = st();
            auto fm = engine();
            if (!fm || !fm->m_system || !ensureGroup()) return false;
            stopTrack();
            auto sys = fm->m_system;
            auto r = sys->createStream(path.c_str(), FMOD_2D, nullptr, &s.sound);
            if (r != FMOD_OK) {
                s.sound = nullptr;
                warnOnce("createStream", static_cast<int>(r));
                return false;
            }
            r = sys->playSound(s.sound, s.group, true, &s.channel);
            if (r != FMOD_OK || !s.channel) {
                s.channel = nullptr;
                warnOnce("playSound", static_cast<int>(r));
                stopTrack();
                return false;
            }
            if (sys->createDSPByType(FMOD_DSP_TYPE_LOWPASS, &s.lowpass) == FMOD_OK && s.lowpass) {
                if (s.channel->addDSP(0, s.lowpass) != FMOD_OK) {
                    s.lowpass->release();
                    s.lowpass = nullptr;
                }
            } else {
                s.lowpass = nullptr;
            }
            apply();
            s.channel->setPaused(false);
            s.serial++;
            return true;
        }

        // Next playable track; tries each file of a round at most once so unreadable files can't loop forever.
        bool playNext() {
            auto& s = st();
            for (size_t tries = 0; tries <= s.playlist.size() && !s.playlist.empty(); ++tries) {
                if (s.next >= s.playlist.size()) shuffle(s);
                s.current = s.playlist[s.next++];
                if (startTrack(s.current)) return true;
            }
            // nothing playable: stay silent
            stopTrack();
            return false;
        }

        void stopCustom() {
            auto& s = st();
            s.customActive = false;
            stopTrack();
            s.playlist.clear();
            s.current.clear();
            s.folderInUse.clear();
        }

        bool startCustom(std::string const& folder) {
            auto& s = st();
            auto files = scan(folder);
            if (files.empty()) return false;
            s.playlist = std::move(files);
            s.folderInUse = folder;
            s.current.clear();
            shuffle(s);
            s.customActive = true;
            playNext();
            return s.channel != nullptr;
        }

        void setTicking(bool on) {
            auto& s = st();
            if (on == s.ticking) return;
            auto sched = CCDirector::get()->getScheduler();
            if (!sched) return;
            if (on) {
                if (!s.ticker) {
                    s.ticker = new Ticker(); // lives for the mod's lifetime
                }
                sched->scheduleSelector(schedule_selector(Ticker::tick), s.ticker, 0.f, false);
            } else if (s.ticker) {
                sched->unscheduleSelector(schedule_selector(Ticker::tick), s.ticker);
            }
            s.ticking = on;
        }

        void applyAll() {
            auto& s = st();
            auto mode = settings::musicMode();

            if (mode == settings::MusicMode::Custom) {
                auto folder = settings::musicFolder();
                if (s.customActive && folder != s.folderInUse) stopCustom();
                if (!s.customActive) startCustom(folder);
                if (s.customActive && s.channel) {
                    apply();
                    gdMuffle(false);
                    gdPause(true);
                    setTicking(true);
                } else {
                    // nothing to play (no / empty folder, FMOD error): GD's menu music simply keeps going
                    stopCustom();
                    setTicking(false);
                    gdPause(false);
                    gdMuffle(false);
                }
            } else {
                stopCustom();
                setTicking(false);
                if (mode == settings::MusicMode::Off) {
                    gdMuffle(false);
                    gdPause(true);
                } else {
                    gdPause(false);
                    gdMuffle(true);
                }
            }
        }

        void Ticker::tick(float) {
            auto& s = st();
            if (s.users <= 0 || !s.customActive) return;
            bool playing = false;
            if (s.channel && s.channel->isPlaying(&playing) == FMOD_OK && playing) return;
            // ended, or the handle went invalid (FMOD restart): next track
            ensureGroup();
            if (!playNext()) setTicking(false); // unplayable: stay silent until the next refresh()
        }
    }

    void acquire() {
        auto& s = st();
        s.users++;
        if (s.users != 1) return;
        applyAll();
    }

    void release() {
        auto& s = st();
        if (s.users <= 0) return;
        s.users--;
        if (s.users != 0) return;
        setTicking(false);
        stopCustom(); // stops the channel, releases sound + DSP
        gdMuffle(false);
        gdPause(false);
    }

    void refresh() {
        if (st().users > 0) applyAll();
    }

    PulseSource pulseSource() {
        PulseSource out;
        auto& s = st();
        // Atlas closed: only the "Swap all BGs with reactive" backgrounds in GD's menus ask. They listen to whatever GD
        // plays; Atlas' music settings do not apply there and nothing is acquired or changed.
        bool open = s.users > 0;
        if (!open && !settings::swapGdBackgrounds()) return out;
        auto mode = open ? settings::musicMode() : settings::MusicMode::GDMenu;
        if (mode == settings::MusicMode::Off) return out;
        auto fm = engine();
        if (mode == settings::MusicMode::Custom && s.customActive && s.group) {
            out.kind = PulseKind::Custom;
            out.group = s.group;
            out.path = s.current;
            out.serial = s.serial;
            out.gain = settingVolume() * (fm ? fm->m_musicVolume : 1.f);
            unsigned ms = 0;
            if (s.channel && s.channel->getPosition(&ms, FMOD_TIMEUNIT_MS) == FMOD_OK) {
                out.havePos = true;
                out.posMs = ms;
            }
            return out;
        }
        // GD menu music (also the fallback of Custom when there is nothing to play), unless we paused it
        if (s.gdPaused || !fm || !fm->m_backgroundMusicChannel) return out;
        if (!open && fm->m_musicVolume <= 0.f) return out; // nothing audible
        out.kind = PulseKind::GD;
        out.group = fm->m_backgroundMusicChannel;
        out.loops = true;
        if (fm->isMusicPlaying(0)) {
            // path GD loaded on music channel 0 (FMODMusic::m_filePath); resolved only when the string changes
            static std::string lastRaw, lastFull;
            auto raw = fm->getActiveMusic(0);
            if (raw != lastRaw) {
                lastRaw = raw;
                lastFull.clear();
                if (!raw.empty()) {
                    lastFull = CCFileUtils::sharedFileUtils()->fullPathForFilename(raw.c_str(), false);
                    std::error_code ec;
                    if (!std::filesystem::exists(fromUtf8(lastFull), ec) || ec) lastFull.clear();
                }
            }
            out.path = lastFull;
            out.serial = static_cast<unsigned>(std::hash<std::string>{}(lastRaw));
            out.havePos = true;
            out.posMs = fm->getMusicTimeMS(0);
        }
        return out;
    }

    size_t countTracks(std::string const& folderUtf8) {
        return scan(folderUtf8).size();
    }
}
