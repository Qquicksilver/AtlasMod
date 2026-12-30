#include "Settings.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace atlas::settings {
    namespace {
        constexpr char const* kAccent = "appearance/accent";
        constexpr char const* kLight = "appearance/light";
        constexpr char const* kMusicMode = "appearance/music-mode";
        constexpr char const* kMusicFolder = "appearance/music-folder";
        constexpr char const* kMuffle = "appearance/music-muffle";
        constexpr char const* kVolume = "appearance/music-volume";
        constexpr char const* kReactive = "appearance/reactive";
        constexpr char const* kPulse = "appearance/reactive-intensity";
        constexpr char const* kPanelOpacity = "appearance/panel-opacity";
        constexpr char const* kPulseOffset = "appearance/reactive-offset-ms";
        constexpr char const* kThumbnails = "appearance/thumbnails";
        constexpr char const* kSwapGdBgs = "appearance/swap-gd-backgrounds";

        constexpr char const* kCheckUpdates = "updates/check";

        constexpr char const* kVisibility = "account/visibility";
        constexpr char const* kAutoPublish = "account/auto-publish";
        constexpr char const* kConsent = "account/publish-consent";
        constexpr char const* kSession = "account/session";
        constexpr char const* kSessionAccount = "account/session-account";
        constexpr char const* kSessionExpires = "account/session-expires";

        int g_revision = 0;
    }

    int revision() {
        return g_revision;
    }

    bool reactive() {
        return Mod::get()->getSavedValue<bool>(kReactive, kDefaultReactive);
    }
    void setReactive(bool value) {
        Mod::get()->setSavedValue<bool>(kReactive, value);
        g_revision++;
    }

    int pulseIntensity() {
        auto v = Mod::get()->getSavedValue<int64_t>(kPulse, static_cast<int64_t>(kDefaultPulse));
        return std::clamp(static_cast<int>(v), 0, 100);
    }
    void setPulseIntensity(int percent) {
        Mod::get()->setSavedValue<int64_t>(kPulse, static_cast<int64_t>(std::clamp(percent, 0, 100)));
        g_revision++;
    }

    int pulseOffsetMs() {
        auto v = Mod::get()->getSavedValue<int64_t>(kPulseOffset, static_cast<int64_t>(kDefaultPulseOffset));
        return std::clamp(static_cast<int>(v), -kMaxPulseOffset, kMaxPulseOffset);
    }
    void setPulseOffsetMs(int ms) {
        Mod::get()->setSavedValue<int64_t>(kPulseOffset, static_cast<int64_t>(std::clamp(ms, -kMaxPulseOffset, kMaxPulseOffset)));
        g_revision++;
    }

    int panelOpacity() {
        auto v = Mod::get()->getSavedValue<int64_t>(kPanelOpacity, static_cast<int64_t>(kDefaultPanelOpacity));
        return std::clamp(static_cast<int>(v), kMinPanelOpacity, 100);
    }
    void setPanelOpacity(int percent) {
        Mod::get()->setSavedValue<int64_t>(kPanelOpacity, static_cast<int64_t>(std::clamp(percent, kMinPanelOpacity, 100)));
        g_revision++;
    }

    bool swapGdBackgrounds() {
        return Mod::get()->getSavedValue<bool>(kSwapGdBgs, kDefaultSwapGdBackgrounds);
    }
    void setSwapGdBackgrounds(bool value) {
        Mod::get()->setSavedValue<bool>(kSwapGdBgs, value);
        g_revision++;
    }

    unsigned accent() {
        auto v = Mod::get()->getSavedValue<int64_t>(kAccent, static_cast<int64_t>(kDefaultAccent));
        return static_cast<unsigned>(v & 0xFFFFFF);
    }
    void setAccent(unsigned rgb) {
        Mod::get()->setSavedValue<int64_t>(kAccent, static_cast<int64_t>(rgb & 0xFFFFFF));
    }

    bool light() {
        return Mod::get()->getSavedValue<bool>(kLight, kDefaultLight);
    }
    void setLight(bool value) {
        Mod::get()->setSavedValue<bool>(kLight, value);
    }

    MusicMode musicMode() {
        int v = static_cast<int>(Mod::get()->getSavedValue<int64_t>(kMusicMode, static_cast<int64_t>(kDefaultMusicMode)));
        if (v < 0 || v > 2) v = static_cast<int>(kDefaultMusicMode);
        return static_cast<MusicMode>(v);
    }
    void setMusicMode(MusicMode mode) {
        Mod::get()->setSavedValue<int64_t>(kMusicMode, static_cast<int64_t>(mode));
    }

    std::string musicFolder() {
        return Mod::get()->getSavedValue<std::string>(kMusicFolder, "");
    }
    void setMusicFolder(std::string const& path) {
        Mod::get()->setSavedValue<std::string>(kMusicFolder, path);
    }

    bool muffle() {
        return Mod::get()->getSavedValue<bool>(kMuffle, kDefaultMuffle);
    }
    void setMuffle(bool value) {
        Mod::get()->setSavedValue<bool>(kMuffle, value);
    }

    int volume() {
        auto v = Mod::get()->getSavedValue<int64_t>(kVolume, static_cast<int64_t>(kDefaultVolume));
        return std::clamp(static_cast<int>(v), 0, 100);
    }
    void setVolume(int percent) {
        Mod::get()->setSavedValue<int64_t>(kVolume, static_cast<int64_t>(std::clamp(percent, 0, 100)));
    }

    bool thumbnails() {
        return Mod::get()->getSavedValue<bool>(kThumbnails, kDefaultThumbnails);
    }
    void setThumbnails(bool value) {
        Mod::get()->setSavedValue<bool>(kThumbnails, value);
    }

    void resetAppearance() {
        setAccent(kDefaultAccent);
        setLight(kDefaultLight);
        setMusicMode(kDefaultMusicMode);
        setMusicFolder("");
        setMuffle(kDefaultMuffle);
        setVolume(kDefaultVolume);
        setReactive(kDefaultReactive);
        setPulseIntensity(kDefaultPulse);
        setPulseOffsetMs(kDefaultPulseOffset);
        setPanelOpacity(kDefaultPanelOpacity);
        setThumbnails(kDefaultThumbnails);
        setSwapGdBackgrounds(kDefaultSwapGdBackgrounds);
    }

    bool checkUpdates() {
        return Mod::get()->getSavedValue<bool>(kCheckUpdates, kDefaultCheckUpdates);
    }
    void setCheckUpdates(bool value) {
        Mod::get()->setSavedValue<bool>(kCheckUpdates, value);
    }

    // ---- Account ----------------------------------------------------------------------------------------------------
    Visibility visibility() {
        int v = static_cast<int>(Mod::get()->getSavedValue<int64_t>(kVisibility, static_cast<int64_t>(kDefaultVisibility)));
        if (v < 0 || v > 2) v = static_cast<int>(kDefaultVisibility);
        return static_cast<Visibility>(v);
    }
    void setVisibility(Visibility v) {
        Mod::get()->setSavedValue<int64_t>(kVisibility, static_cast<int64_t>(v));
    }
    char const* visibilityName(Visibility v) {
        switch (v) {
            case Visibility::Private: return "private";
            case Visibility::Closed: return "closed";
            default: return "public";
        }
    }

    bool autoPublish() {
        return Mod::get()->getSavedValue<bool>(kAutoPublish, kDefaultAutoPublish);
    }
    void setAutoPublish(bool value) {
        Mod::get()->setSavedValue<bool>(kAutoPublish, value);
    }

    Consent publishConsent() {
        auto v = Mod::get()->getSavedValue<std::string>(kConsent, "");
        if (v == "yes") return Consent::Yes;
        if (v == "no") return Consent::No;
        return Consent::Unset;
    }
    void setPublishConsent(bool yes) {
        Mod::get()->setSavedValue<std::string>(kConsent, yes ? "yes" : "no");
    }
    bool autoPublishActive() {
        return autoPublish() && publishConsent() == Consent::Yes;
    }

    std::string sessionToken() {
        return Mod::get()->getSavedValue<std::string>(kSession, "");
    }
    int sessionAccount() {
        return static_cast<int>(Mod::get()->getSavedValue<int64_t>(kSessionAccount, 0));
    }
    int64_t sessionExpires() {
        return Mod::get()->getSavedValue<int64_t>(kSessionExpires, 0);
    }
    void setSession(std::string const& token, int account, int64_t expires) {
        Mod::get()->setSavedValue<std::string>(kSession, token);
        Mod::get()->setSavedValue<int64_t>(kSessionAccount, static_cast<int64_t>(account));
        Mod::get()->setSavedValue<int64_t>(kSessionExpires, expires);
    }
    void clearSession() {
        setSession("", 0, 0);
    }
}
