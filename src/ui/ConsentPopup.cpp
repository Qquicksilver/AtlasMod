#include "ConsentPopup.hpp"
#include "Theme.hpp"
#include "../data/AtlasServer.hpp"
#include "../data/Settings.hpp"

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    ConsentPopup* ConsentPopup::create() {
        auto ret = new ConsentPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool ConsentPopup::init() {
        if (!Popup::init(360.f, 240.f, "square02b_001.png")) return false;
        m_bgSprite->setColor(th::pal().panel); // Atlas surface instead of GD's brown box

        auto title = th::labelGD("Publish your profile?", true, 0.6f, th::pal().textStrong);
        th::fitWidth(title, 320.f);
        m_mainLayer->addChildAtPosition(title, Anchor::Top, {0.f, -28.f});

        char const* visibility = "Public (anyone can see it)";
        if (settings::visibility() == settings::Visibility::Private) visibility = "Private (GD friends only)";
        else if (settings::visibility() == settings::Visibility::Closed) visibility = "Closed (only that it is closed)";

        auto body = CCLabelBMFont::create(
            fmt::format(
                "Atlas can upload this to the Atlas server:\n"
                "- your GD name and account ID\n"
                "- your About Me\n"
                "- your skill chart values\n"
                "- your top 3 hardest levels\n"
                "Private visibility also uploads your\n"
                "GD friends' account IDs.\n"
                "Your visibility: {}\n"
                "You can change or delete this any time in\n"
                "Settings > Account.",
                visibility
            ).c_str(),
            th::fontText()
        );
        body->setAlignment(kCCTextAlignmentLeft);
        body->setScale(th::sameLine(th::kGdText, th::fontText(), 0.65f));
        body->setColor(th::pal().text);
        th::fitWidth(body, 320.f);
        m_mainLayer->addChildAtPosition(body, Anchor::Center, {0.f, 4.f});

        CCSize size = {130.f, 30.f};
        auto notNowSprite = CCNode::create();
        notNowSprite->setContentSize(size);
        notNowSprite->addChild(th::panel(size, th::pal().inset, th::accent()), 0);
        auto notNowLabel = th::labelGD("Not now", true, 0.5f, th::pal().text);
        notNowLabel->setPosition({size.width / 2.f, size.height / 2.f});
        notNowSprite->addChild(notNowLabel, 1);
        auto notNow = CCMenuItemSpriteExtra::create(notNowSprite, this, menu_selector(ConsentPopup::onNotNow));
        m_buttonMenu->addChildAtPosition(notNow, Anchor::Bottom, {-74.f, 28.f});

        auto publish = th::gradientButton(size, "Publish", this, menu_selector(ConsentPopup::onPublish));
        m_buttonMenu->addChildAtPosition(publish, Anchor::Bottom, {74.f, 28.f});

        return true;
    }

    void ConsentPopup::onPublish(CCObject*) {
        settings::setPublishConsent(true);
        settings::setAutoPublish(true);
        this->onClose(nullptr);
        server::publish();
    }

    void ConsentPopup::onNotNow(CCObject*) {
        settings::setPublishConsent(false);
        settings::setAutoPublish(false);
        this->onClose(nullptr);
    }
}
