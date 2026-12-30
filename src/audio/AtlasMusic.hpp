#pragma once

#include <Geode/Geode.hpp>

#include <cstddef>
#include <string>

// Background music while an Atlas page is open: Off, GD's own menu music (muffled / scaled), or a shuffled playlist from
// a folder on Atlas' OWN FMOD channel group. GD's music channel, playMusic and GD's music volume setting are never used
// or changed (same approach as Mythril Recorder's bgm namespace).
namespace atlas::music {
    // Atlas opened / closed. Calls nest (a counter), release() is safe without acquire().
    void acquire();
    void release();

    // Re-reads the appearance settings and applies them live (mode, folder, muffle, volume).
    void refresh();

    // What the Reactive Background has to follow right now (src/audio/MusicPulse):
    //  - Custom: Atlas' own track. group = Atlas' group, path = the file (UTF-8), posMs = channel position, gain = the
    //    volume applied to the channel (Atlas volume setting x GD music volume), serial changes on every (re)start.
    //  - GD: GD's menu music. group = m_backgroundMusicChannel, path = the file GD plays on music channel 0 resolved to
    //    a full path ("" when it is not playing / not found), posMs = getMusicTimeMS(0), loops = true.
    //  - None: Off, GD's music paused by us, Atlas closed. Never the master group.
    //    Exception: with "Swap all BGs with reactive" on, a closed Atlas reports GD's music (listening only).
    // Read-only: this module never touches the caller's DSPs.
    enum class PulseKind { None, GD, Custom };
    struct PulseSource {
        PulseKind kind = PulseKind::None;
        FMOD::ChannelGroup* group = nullptr;
        std::string path;
        unsigned serial = 0;
        bool havePos = false;
        unsigned posMs = 0;
        float gain = 1.f;
        bool loops = false;
    };
    PulseSource pulseSource();

    // Number of audio files (mp3 / ogg / wav) directly inside a folder (UTF-8 path); 0 when it is missing or empty.
    size_t countTracks(std::string const& folderUtf8);
}
