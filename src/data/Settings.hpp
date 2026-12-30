#pragma once

#include <cstdint>
#include <string>

// Appearance settings, stored as Mod saved values.
// Nothing here touches the UI; the theme / music code reads these and applies them.
namespace atlas::settings {
    enum class MusicMode : int { Off = 0, GDMenu = 1, Custom = 2 };

    constexpr unsigned kDefaultAccent = 0xD6DAE0;
    constexpr bool kDefaultLight = false;
    constexpr MusicMode kDefaultMusicMode = MusicMode::GDMenu;
    constexpr bool kDefaultMuffle = false;
    constexpr int kDefaultVolume = 100; // percent (x GD's own music volume)
    constexpr bool kDefaultReactive = true;
    constexpr int kDefaultPulse = 5;          // percent, "Pulse intensity" (0..100)
    constexpr int kDefaultPanelOpacity = 30;  // percent, "Panel opacity" (20..100)
    constexpr int kMinPanelOpacity = 20;
    constexpr int kDefaultPulseOffset = 0;    // ms, "Pulse sync offset" (-200..200), added to the automatic output-latency lookahead
    constexpr int kMaxPulseOffset = 200;
    constexpr bool kDefaultThumbnails = true; // "Load level thumbnails"

    unsigned accent();        // 0xRRGGBB
    void setAccent(unsigned rgb);

    bool light();
    void setLight(bool value);

    MusicMode musicMode();
    void setMusicMode(MusicMode mode);

    std::string musicFolder(); // UTF-8 path, empty = none chosen
    void setMusicFolder(std::string const& path);

    bool muffle();
    void setMuffle(bool value);

    int volume();              // 0..100
    void setVolume(int percent);

    // Reactive Background (music-reactive gradient behind Atlas, translucent panels). Dark mode only: in light mode the
    // theme code ignores it.
    bool reactive();
    void setReactive(bool value);

    int pulseIntensity();       // 0..100
    void setPulseIntensity(int percent);

    int pulseOffsetMs();        // -200..200
    void setPulseOffsetMs(int ms);

    int panelOpacity();         // 20..100
    void setPanelOpacity(int percent);

    // "Swap all BGs with reactive": the reactive background in GD's own menus too (hooks/GDBackgrounds). Independent of
    // reactive() and of light mode.
    constexpr bool kDefaultSwapGdBackgrounds = false;
    bool swapGdBackgrounds();
    void setSwapGdBackgrounds(bool value);

    // Load level thumbnails (levelthumbs.prevter.me and the Pointercrate thumbnail URLs). Off = Atlas never requests an
    // image; the striped placeholder stays.
    bool thumbnails();
    void setThumbnails(bool value);

    // Bumped by every setter above and by resetAppearance(); lets a running node notice a change without reading the
    // saved values every frame.
    int revision();

    // Puts every appearance setting back to its default (the music folder is cleared too).
    void resetAppearance();

    // "Check for updates" (updates/check). Not an appearance setting: resetAppearance() leaves it alone.
    constexpr bool kDefaultCheckUpdates = true;
    bool checkUpdates();
    void setCheckUpdates(bool value);

    // ---- Account (Atlas online profile), Mod saved values account/* ----
    enum class Visibility : int { Public = 0, Private = 1, Closed = 2 };
    constexpr Visibility kDefaultVisibility = Visibility::Public;
    constexpr bool kDefaultAutoPublish = true;

    Visibility visibility();              // account/visibility (int64 0 public, 1 private, 2 closed)
    void setVisibility(Visibility v);
    char const* visibilityName(Visibility v); // "public" / "private" / "closed" (the server's words)

    bool autoPublish();                   // account/auto-publish
    void setAutoPublish(bool value);

    // account/publish-consent: did the player agree to upload their profile? Missing = never asked / not answered.
    // Nothing is published unless it is Yes (the gate is in AtlasServer.cpp, publishNow).
    enum class Consent { Unset, Yes, No };
    Consent publishConsent();             // saved as "yes" / "no"
    void setPublishConsent(bool yes);
    bool autoPublishActive();             // auto-publish on AND consent given (what the switch shows)

    // Atlas' own session token (NOT an Argon token): account/session, account/session-account,
    // account/session-expires (unix seconds, 0 = unknown).
    std::string sessionToken();
    int sessionAccount();
    int64_t sessionExpires();
    void setSession(std::string const& token, int account, int64_t expires);
    void clearSession();
}
