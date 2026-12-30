#include "UpdatePopup.hpp"
#include "Theme.hpp"
#include "../data/Update.hpp"

#include <algorithm>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    UpdatePopup* UpdatePopup::create() {
        auto ret = new UpdatePopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool UpdatePopup::init() {
        if (!Popup::init(360.f, 240.f, "square02b_001.png")) return false;
        m_bgSprite->setColor(th::pal().panel); // Atlas surface instead of GD's brown box

        auto title = th::labelGD("Update available", true, 0.6f, th::pal().textStrong);
        th::fitWidth(title, 320.f);
        m_mainLayer->addChildAtPosition(title, Anchor::Top, {0.f, -28.f});

        auto versions = th::labelGD(
            fmt::format("You have {}. The newest version is {}.", update::currentText(), update::latestText()),
            false, 0.7f, th::pal().text
        );
        th::fitWidth(versions, 320.f);
        m_mainLayer->addChildAtPosition(versions, Anchor::Top, {0.f, -54.f});

        auto notes = update::notes();
        if (!notes.empty()) {
            CCSize box = {320.f, 112.f};
            auto back = th::panel(box, th::pal().inset, th::pal().borderField);
            back->setAnchorPoint({0.5f, 0.5f});
            m_mainLayer->addChildAtPosition(back, Anchor::Center, {0.f, -10.f});

            auto body = CCLabelBMFont::create(notes.c_str(), th::fontText());
            body->setAlignment(kCCTextAlignmentLeft);
            body->setColor(th::pal().text);
            // shrink until both sides fit inside the box
            auto size = body->getContentSize();
            float scale = th::sameLine(th::kGdText, th::fontText(), 0.65f);
            if (size.width > 0.f) scale = std::min(scale, (box.width - 16.f) / size.width);
            if (size.height > 0.f) scale = std::min(scale, (box.height - 12.f) / size.height);
            body->setScale(scale);
            body->setPosition({box.width / 2.f, box.height / 2.f});
            back->addChild(body, 3);
        }

        CCSize size = {130.f, 30.f};
        auto laterSprite = CCNode::create();
        laterSprite->setContentSize(size);
        laterSprite->addChild(th::panel(size, th::pal().inset, th::accent()), 0);
        auto laterLabel = th::labelGD("Later", true, 0.5f, th::pal().text);
        laterLabel->setPosition({size.width / 2.f, size.height / 2.f});
        laterSprite->addChild(laterLabel, 1);
        auto later = CCMenuItemSpriteExtra::create(laterSprite, this, menu_selector(UpdatePopup::onLater));
        m_buttonMenu->addChildAtPosition(later, Anchor::Bottom, {-74.f, 28.f});

        auto download = th::gradientButton(size, "Download", this, menu_selector(UpdatePopup::onDownload));
        m_buttonMenu->addChildAtPosition(download, Anchor::Bottom, {74.f, 28.f});

        return true;
    }

    void UpdatePopup::onLater(CCObject*) {
        this->onClose(nullptr);
    }

    void UpdatePopup::onDownload(CCObject*) {
        update::openDownloadPage();
        this->onClose(nullptr);
    }
}
