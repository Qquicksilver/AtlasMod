#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/ProfilePage.hpp>

#include <optional>

#include "data/Update.hpp"
#include "ui/AtlasLayer.hpp"

using namespace geode::prelude;

// Main menu: Atlas button in the bottom row (next to the Geode / profile buttons).
class $modify(AtlasMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        if (auto menu = this->getChildByID("bottom-menu")) {
            auto button = atlas::createAtlasButton(this, menu_selector(AtlasMenuLayer::onAtlas));
            if (atlas::update::available()) atlas::addUpdateDot(button); // cached answer only, no request here
            menu->addChild(button);
            menu->updateLayout();
        }
        return true;
    }

    void onAtlas(CCObject*) {
        atlas::AtlasLayer::open(atlas::AtlasLayer::Origin::Menu);
    }
};

// Creator page ("custom levels"): Atlas button in the bottom-left menu added by Node IDs.
class $modify(AtlasCreatorLayer, CreatorLayer) {
    bool init() {
        if (!CreatorLayer::init()) return false;

        auto button = atlas::createAtlasButton(this, menu_selector(AtlasCreatorLayer::onAtlas));
        if (atlas::update::available()) atlas::addUpdateDot(button);
        if (auto menu = this->getChildByID("bottom-left-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        } else {
            // Fallback if the node ID is missing: own menu in the bottom-left corner.
            auto fallbackMenu = CCMenu::create();
            fallbackMenu->setPosition({0.f, 0.f});
            button->setPosition({28.f, 28.f});
            fallbackMenu->addChild(button);
            this->addChild(fallbackMenu, 10);
        }
        return true;
    }

    void onAtlas(CCObject*) {
        atlas::AtlasLayer::open(atlas::AtlasLayer::Origin::Creator);
    }
};

// GD's profile popup (FLAlertLayer): round Atlas button on the left of the popup. Own profile -> Atlas on the Profile
// tab; any other player -> viewer mode for that player. Atlas is pushed (not replaced), so Back returns to the popup.
class $modify(AtlasProfilePage, ProfilePage) {
    struct Fields {
        std::optional<atlas::profile::ViewedPlayer> player; // refreshed on every page load
    };

    void loadPageFromUserInfo(GJUserScore* score) {
        ProfilePage::loadPageFromUserInfo(score);
        if (!score) return;
        m_fields->player = atlas::profile::viewedFromScore(score);

        // The page reloads (refresh, user info changes): add the button only once.
        auto const id = "atlas-profile-menu"_spr;
        if (m_mainLayer->getChildByID(id)) return;

        // The popup background is 440 x 290 around the screen centre and m_mainLayer's origin is the screen's
        // bottom-left corner (Node IDs positions its menus the same way, winSize / 2 + offset). The button sits just
        // outside the left edge of the popup, below the close button; clamped so it never leaves the screen.
        auto win = CCDirector::sharedDirector()->getWinSize();
        float diameter = 34.f;
        float x = std::max(diameter / 2.f + 4.f, win.width / 2.f - 220.f - diameter / 2.f - 8.f);
        float y = win.height / 2.f + 95.f;

        auto menu = CCMenu::create();
        menu->setID(id);
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({0.f, 0.f});

        auto button = atlas::createAtlasButton(this, menu_selector(AtlasProfilePage::onAtlasProfile));
        float s = diameter / std::max(1.f, button->getContentSize().width);
        button->setScale(s);
        button->m_baseScale = s; // CCMenuItemSpriteExtra animates back to m_baseScale after a press
        button->setPosition({x, y});
        menu->addChild(button);
        m_mainLayer->addChild(menu, 20);
    }

    void onAtlasProfile(CCObject*) {
        auto const& player = m_fields->player;
        auto mine = GJAccountManager::sharedState()->m_accountID;
        bool own = m_ownProfile || (mine > 0 && m_accountID == mine);
        if (own || !player) {
            atlas::AtlasLayer::push(std::nullopt);
        } else {
            atlas::AtlasLayer::push(*player);
        }
    }
};
