#pragma once

#include <Geode/Geode.hpp>
#include "../data/ProfileService.hpp"

#include <array>
#include <optional>

namespace atlas {
    // Full-screen Atlas scene: sidebar on the left, the active page on the right.
    class AtlasLayer : public cocos2d::CCLayer {
    public:
        // Where the player came from, so Back returns to the same screen.
        // `Pushed` = opened with pushScene (from GD's profile popup): Back pops the scene instead of replacing it.
        enum class Origin { Menu, Creator, Pushed };

        static AtlasLayer* create(Origin origin, std::optional<profile::ViewedPlayer> viewed = std::nullopt);
        static cocos2d::CCScene* scene(Origin origin, std::optional<profile::ViewedPlayer> viewed = std::nullopt);

        // Switches to the Atlas scene with a fade transition.
        static void open(Origin origin);

        // Pushes Atlas on top of the running scene (fade). No player = the own profile on the Profile tab; a player =
        // viewer mode: only that player's Profile tab. Back pops back to the scene underneath.
        static void push(std::optional<profile::ViewedPlayer> viewed = std::nullopt);

        // Sidebar tabs in display order. The enum value is the nav item's tag and the index into the pill / label arrays.
        enum Tab : int { TabProfile, TabList, TabPlayers, TabAdvisor, TabGoals, TabCompletions, TabSettings, TabCount };

        ~AtlasLayer() override;

    protected:
        bool init(Origin origin, std::optional<profile::ViewedPlayer> viewed);
        void onEnter() override;
        void onExit() override;
        void onEnterTransitionDidFinish() override;
        void askPublishConsent();         // first launch: the "Publish your profile?" popup (own Atlas only)
        void keyBackClicked() override;
        void onBack(cocos2d::CCObject*);
        void onNav(cocos2d::CCObject*);

        // Swaps the page area to the tab and moves the selected pill to it. `force` rebuilds the page of the current tab.
        void showTab(int tab, bool force = false);

        void buildSidebar();
        void buildBackground();          // reactive black + gradient (only in reactive mode)
        void loadTheme();                // accent + light mode from the saved settings
        void refreshTheme();             // rebuilds sidebar + page after a theme change
        void buildUpdateButton();        // "Update Atlas" (not in viewer mode)
        void refreshUpdateButton();      // shows it only while an update is known
        void onUpdateInfo();             // the update check answered or its setting changed
        void onUpdate(cocos2d::CCObject*);
        void releaseMusic();

        static constexpr int kTabCount = TabCount;

        Origin m_origin = Origin::Menu;
        std::optional<profile::ViewedPlayer> m_viewed; // viewer mode: only the Profile tab, of this player
        int m_tab = -1;
        int m_settingsScreen = 0;       // 0 = category list, 1 = Appearance, 2 = Account (kept across a theme rebuild)
        bool m_musicHeld = false;
        bool m_closing = false;         // Pushed: popScene already requested
        bool m_overAtlas = false;       // Pushed on top of another Atlas scene (Player List -> viewer): music is handed over
        float m_unit = 1.f;
        float m_sideW = 0.f;
        cocos2d::CCSize m_winSize;
        cocos2d::CCNode* m_page = nullptr;
        CCMenuItemSpriteExtra* m_updateButton = nullptr;
        std::array<cocos2d::CCNode*, kTabCount> m_pills = {};
        std::array<cocos2d::CCLabelBMFont*, kTabCount> m_navLabels = {};
    };

    // The round Atlas button used on the main menu and the Creator page.
    ::CCMenuItemSpriteExtra* createAtlasButton(cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector);

    // Small blue dot at the top right of an Atlas button (main menu / Creator page, when an update is known).
    void addUpdateDot(::CCMenuItemSpriteExtra* button);
}
