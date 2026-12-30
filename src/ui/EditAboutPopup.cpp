#include "EditAboutPopup.hpp"
#include "Theme.hpp"

using namespace geode::prelude;
namespace th = atlas::theme;

namespace {
    // Printable ASCII 0x20-0x7E, the characters the server accepts (newline is not typable in a single-line field).
    std::string asciiFilter() {
        std::string f;
        for (int c = 0x20; c <= 0x7E; c++) f.push_back(static_cast<char>(c));
        return f;
    }
}

namespace atlas {
    EditAboutPopup* EditAboutPopup::create(std::string current, std::function<void(std::string const&)> onSave) {
        auto ret = new EditAboutPopup();
        if (ret->init(std::move(current), std::move(onSave))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool EditAboutPopup::init(std::string current, std::function<void(std::string const&)> onSave) {
        if (!Popup::init(340.f, 170.f)) return false;
        m_onSave = std::move(onSave);

        this->setTitle("About Me", th::fontBold(), th::sameLine(th::kGdTitle, th::fontBold(), 0.7f));

        m_input = th::textInput(300.f, "Write something about yourself...");
        m_input->setFilter(asciiFilter()); // TextInput::setFilter (TextInput.hpp, applied to typed / pasted text)
        m_input->setMaxCharCount(kAboutMaxChars);
        // setString does not run the filter (TextInput.cpp setString), so old text is cleaned by hand; a single-line field
        // shows no line breaks, so they become spaces.
        for (auto& c : current) if (c == '\n') c = ' ';
        m_input->setString(text::limitAbout(current));
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, 8.f});

        auto hint = th::labelGD(fmt::format("Up to {} characters", kAboutMaxChars), false, 0.6f, ccc3(255, 255, 255));
        hint->setOpacity(150);
        m_mainLayer->addChildAtPosition(hint, Anchor::Center, {0.f, -18.f});

        auto saveBtn = th::gradientButton({90.f, 30.f}, "Save", this, menu_selector(EditAboutPopup::onSaveClicked));
        m_buttonMenu->addChildAtPosition(saveBtn, Anchor::Bottom, {0.f, 28.f});

        return true;
    }

    void EditAboutPopup::onSaveClicked(CCObject*) {
        std::string text = text::limitAbout(m_input->getString()); // charset + 300 chars + 6 newlines, enforced again here
        if (m_onSave) m_onSave(text);
        this->onClose(nullptr);
    }
}
