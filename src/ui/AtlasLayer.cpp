#include "AtlasLayer.hpp"
#include "AdvisorPage.hpp"
#include "CompletionsPage.hpp"
#include "ConsentPopup.hpp"
#include "GoalsPage.hpp"
#include "ListPage.hpp"
#include "PlayersPage.hpp"
#include "ProfilePage.hpp"
#include "ReactiveBackground.hpp"
#include "ScrollKit.hpp"
#include "SettingsPage.hpp"
#include "Theme.hpp"
#include "UpdatePopup.hpp"
#include "../audio/AtlasMusic.hpp"
#include "../data/AtlasServer.hpp"
#include "../data/Settings.hpp"
#include "../data/Update.hpp"

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // Design reference: 1280x720. `unit` converts design pixels to GD units.
    static constexpr float kSidebarW = 200.f;

    namespace {
        struct NavItem {
            char const* name;
            int tag;
        };
        constexpr NavItem kNavTop[] = {
            {"Profile", AtlasLayer::TabProfile}, {"List", AtlasLayer::TabList}, {"Players", AtlasLayer::TabPlayers},
            {"Advisor", AtlasLayer::TabAdvisor}, {"Goals", AtlasLayer::TabGoals},
            {"Completions", AtlasLayer::TabCompletions},
        };
        constexpr NavItem kNavBottom = {"Settings", AtlasLayer::TabSettings};
    }

    CCMenuItemSpriteExtra* createAtlasButton(CCObject* target, SEL_MenuHandler selector) {
        // Atlas logo centered on a dark gray circle (auto-fitted by CircleButtonSprite).
        auto sprite = CircleButtonSprite::createWithSprite(
            "atlasLogo.png"_spr, 1.f, CircleBaseColor::Gray, CircleBaseSize::MediumAlt
        );
        // Black disc over the bright gray base, leaving the base's outer rim visible,
        // under the logo (the logo is the base's child, drawn at a higher z).
        auto base = sprite->getContentSize();
        auto disc = CCDrawNode::create();
        // drawCircle (not drawDot: GD draws dots as squares)
        disc->drawCircle({base.width / 2.f, base.height / 2.f}, base.width * 0.41f, ccc4f(0.f, 0.f, 0.f, 1.f), 0.f, ccc4f(0.f, 0.f, 0.f, 0.f), 64);
        sprite->addChild(disc, 0);
        if (auto top = sprite->getTopNode()) sprite->reorderChild(top, 1);
        auto button = CCMenuItemSpriteExtra::create(sprite, target, selector);
        button->setID("atlas-button"_spr);
        return button;
    }

    void addUpdateDot(CCMenuItemSpriteExtra* button) {
        if (!button) return;
        auto image = button->getNormalImage();
        if (!image) return;
        auto size = image->getContentSize();
        auto dot = CCDrawNode::create();
        CCPoint center = {size.width * 0.84f, size.height * 0.84f};
        ccColor4F none = ccc4f(0.f, 0.f, 0.f, 0.f);
        // drawCircle, never drawDot (GD draws dots as squares): dark disc, smaller blue disc on it
        dot->drawCircle(center, size.width * 0.15f, th::c4f(ccc3(0x0C, 0x0D, 0x10)), 0.f, none, 32);
        dot->drawCircle(center, size.width * 0.11f, th::c4f(th::kBlueFrom), 0.f, none, 32);
        image->addChild(dot, 2);
    }

    AtlasLayer* AtlasLayer::create(Origin origin, std::optional<profile::ViewedPlayer> viewed) {
        auto ret = new AtlasLayer();
        if (ret->init(origin, std::move(viewed))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    CCScene* AtlasLayer::scene(Origin origin, std::optional<profile::ViewedPlayer> viewed) {
        auto scene = CCScene::create();
        scene->addChild(AtlasLayer::create(origin, std::move(viewed)));
        return scene;
    }

    void AtlasLayer::push(std::optional<profile::ViewedPlayer> viewed) {
        auto director = CCDirector::sharedDirector();
        auto scene = AtlasLayer::scene(Origin::Pushed, std::move(viewed));
        // Pushed from inside Atlas (Player List -> viewer): the scene underneath is an Atlas scene that takes over the
        // music again when this one pops (see keyBackClicked).
        if (auto running = director->getRunningScene(); running && running->getChildByID("AtlasLayer"_spr)) {
            if (auto layer = scene->getChildByType<AtlasLayer>(0)) layer->m_overAtlas = true;
        }
        director->pushScene(CCTransitionFade::create(0.4f, scene));
    }

    void AtlasLayer::open(Origin origin) {
        CCDirector::sharedDirector()->replaceScene(CCTransitionFade::create(0.4f, AtlasLayer::scene(origin)));
    }

    AtlasLayer::~AtlasLayer() {
        // Normally released in onExit / keyBackClicked; this covers a layer that is destroyed some other way.
        this->releaseMusic();
    }

    bool AtlasLayer::init(Origin origin, std::optional<profile::ViewedPlayer> viewed) {
        if (!CCLayer::init()) return false;
        m_origin = origin;
        m_viewed = std::move(viewed);
        this->setID("AtlasLayer"_spr);
        this->setKeypadEnabled(true); // keyBackClicked (Esc / back)

        auto win = CCDirector::sharedDirector()->getWinSize();
        float u = std::min(win.width / 1280.f, win.height / 720.f);
        m_unit = u;
        m_sideW = kSidebarW * u;
        m_winSize = win;

        // Appearance settings are applied every time Atlas opens (accent, light mode); the music in onEnter.
        this->loadTheme();
        this->buildBackground();
        this->buildSidebar();

        // Page area (the sidebar draws on top of it). Profile first.
        this->showTab(TabProfile);
        this->buildUpdateButton();

        return true;
    }

    void AtlasLayer::loadTheme() {
        th::setUnit(m_unit);
        th::setLight(settings::light());
        th::setAccent(th::hex(settings::accent()));
        // Reactive Background is dark mode only (black behind, translucent panels would make light text surfaces unreadable)
        th::setReactive(settings::reactive() && !settings::light());
        th::setPanelAlpha(settings::panelOpacity() / 100.f);
    }

    // Solid black + beat gradient behind everything (z -10, below the page at 1 and the sidebar at 5).
    void AtlasLayer::buildBackground() {
        if (!th::reactive()) return;
        if (auto bg = ReactiveBackground::create(m_winSize)) {
            bg->setID("reactive-background"_spr);
            this->addChild(bg, -10);
        }
    }

    void AtlasLayer::onEnter() {
        CCLayer::onEnter();
        if (!m_musicHeld) {
            m_musicHeld = true;
            music::acquire();
        }
        if (!m_viewed) {
            // set on every enter: a second Atlas scene on top takes the listener over while it is open
            WeakRef<AtlasLayer> weak = this;
            update::setListener([weak] {
                geode::queueInMainThread([weak] {
                    if (auto self = weak.lock()) self->onUpdateInfo();
                });
            });
            update::checkIfDue();
            this->refreshUpdateButton();
        }
    }

    // "Update Atlas", bottom right corner of the screen on every tab. Built once (hidden unless an update is known) so
    // its menu is registered for touches before any popup can be open; later only its visibility changes.
    void AtlasLayer::buildUpdateButton() {
        if (m_viewed) return;
        float u = m_unit;
        auto menu = ui::FloatingMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize(m_winSize);
        menu->setID("update-menu"_spr);
        this->addChild(menu, 6);

        CCSize size = {170.f * u, 40.f * u};
        auto button = th::gradientButton(size, "Update Atlas", this, menu_selector(AtlasLayer::onUpdate));
        // at least 16 GD units from the right edge: the page scrollbar and its grab area are there
        float right = std::max(20.f * u, 16.f);
        button->setPosition({m_winSize.width - right - size.width / 2.f, 20.f * u + size.height / 2.f});
        button->setID("update-button"_spr);
        menu->addChild(button);
        m_updateButton = button;
        this->refreshUpdateButton();
    }

    void AtlasLayer::refreshUpdateButton() {
        if (!m_updateButton) return;
        bool show = update::available();
        m_updateButton->setVisible(show);
        m_updateButton->setEnabled(show);
    }

    void AtlasLayer::onUpdateInfo() {
        this->refreshUpdateButton();
        if (m_tab == TabSettings) {
            if (auto page = typeinfo_cast<SettingsPage*>(m_page)) page->updateInfoChanged();
        }
    }

    void AtlasLayer::onUpdate(CCObject*) {
        if (!update::available()) return;
        if (auto popup = UpdatePopup::create()) popup->show();
    }

    void AtlasLayer::onExit() {
        this->releaseMusic();
        CCLayer::onExit();
    }

    void AtlasLayer::onEnterTransitionDidFinish() {
        CCLayer::onEnterTransitionDidFinish();
        // One frame later: during the transition the running scene is still the transition itself.
        WeakRef<AtlasLayer> weak = this;
        geode::queueInMainThread([weak] {
            if (auto self = weak.lock()) self->askPublishConsent();
        });
    }

    void AtlasLayer::askPublishConsent() {
        static bool askedThisLaunch = false; // closed without an answer: ask again next launch
        if (askedThisLaunch || m_viewed || settings::publishConsent() != settings::Consent::Unset) return;
        if (!server::loggedIn()) return;
        if (CCDirector::sharedDirector()->getRunningScene() != this->getParent()) return;
        if (auto popup = ConsentPopup::create()) {
            askedThisLaunch = true;
            popup->show();
        }
    }

    void AtlasLayer::releaseMusic() {
        if (!m_musicHeld) return;
        m_musicHeld = false;
        music::release();
    }

    // Rebuilds the whole scene (sidebar + current page) after the theme changed. The settings page asks for it one
    // frame after the button press, so nothing that is being touched is removed.
    void AtlasLayer::refreshTheme() {
        int tab = m_tab;
        this->loadTheme();
        this->removeAllChildrenWithCleanup(true);
        m_page = nullptr;
        m_tab = -1;
        m_pills = {};
        m_navLabels = {};
        m_updateButton = nullptr;
        this->buildBackground();
        this->buildSidebar();
        this->showTab(tab < 0 ? TabProfile : tab, true);
        this->buildUpdateButton();
    }

    void AtlasLayer::buildSidebar() {
        auto win = m_winSize;
        float u = m_unit;
        float sideW = m_sideW;

        // ---- sidebar ----
        auto sidebar = CCNode::create();
        sidebar->setContentSize({sideW, win.height});
        sidebar->setAnchorPoint({0.f, 0.f});
        sidebar->setID("sidebar"_spr);
        sidebar->addChild(th::surfaceRect({sideW, win.height}, th::pal().sidebar), 0);
        auto edge = th::rect({std::max(1.f, u), win.height}, th::pal().border);
        edge->setPosition({sideW - std::max(1.f, u), 0.f});
        sidebar->addChild(edge, 1);
        this->addChild(sidebar, 5);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({sideW, win.height});
        sidebar->addChild(menu, 3);

        // Back button: 44x44 dark rounded square with a silver chevron (matches the mockup).
        float bs = 44.f * u;
        auto backSpr = CCNode::create();
        backSpr->setContentSize({bs, bs});
        backSpr->addChild(th::panel({bs, bs}, th::pal().panelInner, th::pal().borderField), 0);
        auto chevron = CCDrawNode::create();
        float cx = bs / 2.f, cy = bs / 2.f, a = 7.f * u;
        auto silver = th::c4f(th::pal().heading);
        chevron->drawSegment({cx + a * 0.5f, cy + a}, {cx - a * 0.5f, cy}, 1.6f * u, silver);
        chevron->drawSegment({cx - a * 0.5f, cy}, {cx + a * 0.5f, cy - a}, 1.6f * u, silver);
        backSpr->addChild(chevron, 1);
        auto backBtn = CCMenuItemSpriteExtra::create(backSpr, this, menu_selector(AtlasLayer::onBack));
        backBtn->setPosition({14.f * u + bs / 2.f, win.height - 20.f * u - bs / 2.f});
        backBtn->setID("back-button"_spr);
        menu->addChild(backBtn);

        // Logo + letter-spaced name
        float headerY = win.height - 92.f * u;
        auto logo = CCSprite::create("atlasLogo.png"_spr);
        if (logo) {
            logo->setScale(44.f * u / std::max(1.f, logo->getContentSize().height));
            logo->setPosition({40.f * u, headerY});
            sidebar->addChild(logo, 3);
        }
        auto name = th::labelPx("A T L A S", th::fontBold(), 26.f, u, th::pal().heading);
        name->setAnchorPoint({0.f, 0.5f});
        name->setPosition({70.f * u, headerY});
        th::fitWidth(name, (kSidebarW - 70.f - 12.f) * u);
        sidebar->addChild(name, 3);

        // Nav items: the selected one gets an accent outline (see showTab).
        float itemW = 168.f * u, itemH = 40.f * u;
        auto makeItem = [&](NavItem const& item, float y) {
            auto node = CCNode::create();
            node->setContentSize({itemW, itemH});
            auto pill = th::accentOutline({itemW, itemH});
            pill->setVisible(false);
            node->addChild(pill, 0);
            auto text = th::labelPx(item.name, th::fontBold(), 21.f, u, th::pal().text);
            th::fitWidth(text, itemW - 24.f * u);
            text->setAnchorPoint({0.f, 0.5f});
            text->setPosition({16.f * u, itemH / 2.f});
            node->addChild(text, 1);
            m_pills[item.tag] = pill;
            m_navLabels[item.tag] = text;
            auto button = CCMenuItemSpriteExtra::create(node, this, menu_selector(AtlasLayer::onNav));
            button->setTag(item.tag);
            button->setPosition({sideW / 2.f, y});
            menu->addChild(button);
        };

        // Viewer mode: only the Profile tab exists (the other items are not created at all).
        float y = win.height - 170.f * u;
        for (auto const& item : kNavTop) {
            if (m_viewed && item.tag != TabProfile) continue;
            makeItem(item, y);
            y -= 52.f * u;
        }
        if (!m_viewed) makeItem(kNavBottom, 44.f * u);
    }

    void AtlasLayer::onBack(CCObject*) {
        this->keyBackClicked();
    }

    void AtlasLayer::keyBackClicked() {
        // GD's menu music + the user's volume come back first, then the menu scene is built. Exception: when the scene
        // underneath is another Atlas scene its onEnter acquires the music at the start of the pop transition and this
        // scene's onExit releases it at the end (users counter 1 -> 2 -> 1), so the music does not stop and restart.
        if (!(m_origin == Origin::Pushed && m_overAtlas)) this->releaseMusic();
        if (m_origin == Origin::Pushed) {
            if (m_closing) return; // a second Back during the fade would pop the scene underneath too
            m_closing = true;
            // Opened with pushScene (GD's profile popup): pop back to the scene underneath.
            CCDirector::sharedDirector()->popSceneWithTransition(0.4f, kPopTransitionFade);
            return;
        }
        // Return to wherever the player came from.
        CCScene* target = m_origin == Origin::Creator ? CreatorLayer::scene() : MenuLayer::scene(false);
        CCDirector::sharedDirector()->replaceScene(CCTransitionFade::create(0.4f, target));
    }

    void AtlasLayer::onNav(CCObject* sender) {
        int tag = static_cast<CCNode*>(sender)->getTag();
        if (m_viewed && tag != TabProfile) return;
        if (tag == TabSettings && m_tab != TabSettings) m_settingsScreen = 0; // always open on the category list
        this->showTab(tag);
    }

    void AtlasLayer::showTab(int tag, bool force) {
        if (tag < 0 || tag >= kTabCount || (tag == m_tab && !force)) return;
        if (m_viewed && tag != TabProfile) return;
        m_tab = tag;

        // Selected outline + text colors
        for (int i = 0; i < kTabCount; i++) {
            bool selected = i == tag;
            if (m_pills[i]) m_pills[i]->setVisible(selected);
            if (m_navLabels[i]) m_navLabels[i]->setColor(selected ? th::pal().heading : th::pal().text);
        }

        if (m_page) {
            m_page->removeFromParentAndCleanup(true);
            m_page = nullptr;
        }

        // Profile keeps its centered column; every other tab fills the area from the sidebar to the screen edge.
        CCSize size = {m_winSize.width - m_sideW, m_winSize.height};
        CCNode* page = nullptr;
        std::string id;
        switch (tag) {
            case TabProfile:
                page = ProfilePage::create(size, m_unit, [weak = WeakRef<AtlasLayer>(this)] {
                    // Called one frame after the button press (ProfilePage defers it), the page is replaced here.
                    if (auto self = weak.lock()) self->showTab(TabAdvisor);
                }, m_viewed);
                id = "profile-page"_spr;
                break;
            case TabList:
                page = ListPage::create(size, m_unit);
                id = "list-page"_spr;
                break;
            case TabPlayers:
                page = PlayersPage::create(size, m_unit);
                id = "players-page"_spr;
                break;
            case TabAdvisor:
                page = AdvisorPage::create(size, m_unit);
                id = "advisor-page"_spr;
                break;
            case TabGoals:
                page = GoalsPage::create(size, m_unit);
                id = "goals-page"_spr;
                break;
            case TabCompletions:
                page = CompletionsPage::create(size, m_unit);
                id = "completions-page"_spr;
                break;
            case TabSettings: {
                WeakRef<AtlasLayer> weak = this;
                page = SettingsPage::create(
                    size, m_unit, m_settingsScreen,
                    [weak](int screen) {
                        if (auto self = weak.lock()) self->m_settingsScreen = screen;
                    },
                    [weak] {
                        // The theme changed: rebuild everything, but not while the pressed button is still handling its touch.
                        geode::queueInMainThread([weak] {
                            if (auto self = weak.lock()) self->refreshTheme();
                        });
                    }
                );
                id = "settings-page"_spr;
                break;
            }
            default:
                break;
        }
        if (!page) return;
        page->setID(id);
        page->setPosition({m_sideW, 0.f});
        this->addChild(page, 1);
        m_page = page;
    }
}
