#pragma once

#include "../data/Text.hpp"

#include <Geode/Geode.hpp>
#include <functional>

namespace atlas {
    constexpr size_t kAboutMaxChars = text::kAboutMaxChars; // server limit (see data/Text.hpp)

    // Popup to edit the "About Me" text (stored in Mod saved values under "about-me").
    // NOTE: Geode's TextInput is single-line, so the text is typed on one line and
    // wrapped when displayed on the profile. Only printable ASCII (0x20-0x7E) can be typed, at most 300 characters; the
    // server also allows up to 6 newlines, which the single-line field never produces (text::limitAbout still enforces it).
    class EditAboutPopup : public geode::Popup {
    public:
        static EditAboutPopup* create(std::string current, std::function<void(std::string const&)> onSave);

    protected:
        bool init(std::string current, std::function<void(std::string const&)> onSave);
        void onSaveClicked(cocos2d::CCObject*);

        geode::TextInput* m_input = nullptr;
        std::function<void(std::string const&)> m_onSave;
    };
}
