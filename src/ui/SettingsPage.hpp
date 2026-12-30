#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <functional>
#include <string>

namespace atlas {
    // The Settings tab: full width like the Advisor. Screen 0 = the category cards, screen 1 = Appearance, screen 2 = Account.
    class SettingsPage : public cocos2d::CCNode {
    public:
        enum Screen : int { ScreenHome = 0, ScreenAppearance = 1, ScreenAccount = 2 };

        // `onScreen` is told which screen is showing (the scene keeps it across a theme rebuild); `onTheme` asks the
        // scene to rebuild itself after the accent colour / light mode changed.
        static SettingsPage* create(cocos2d::CCSize size, float unit, int screen, std::function<void(int)> onScreen,
                                    std::function<void()> onTheme);

        void updateInfoChanged(); // the update check answered: redraw the "About Atlas" card

    protected:
        bool init(cocos2d::CCSize size, float unit, int screen, std::function<void(int)> onScreen,
                  std::function<void()> onTheme);

        void rebuild(bool toTop);
        void rebuildLater(bool toTop = false); // from button handlers: the pressed button is removed by the rebuild
        void setScreen(int screen);

        void buildHome();
        void buildAppearance();
        float appearanceHeight() const;
        void buildAccount();
        float accountHeight() const;
        void updateAccountLabels();  // status lines of the Account screen, updated in place

        // callbacks
        void onOpenCategory(cocos2d::CCObject*);  // tag = category index (0 Appearance, 1 Account)
        void onVerify(cocos2d::CCObject*);
        void onVisibility(cocos2d::CCObject*);    // tag = settings::Visibility
        void onToggleAutoPublish(cocos2d::CCObject*);
        void onPublish(cocos2d::CCObject*);
        void onDeleteProfile(cocos2d::CCObject*);
        void onBackHome(cocos2d::CCObject*);
        void onReset(cocos2d::CCObject*);
        void onPreset(cocos2d::CCObject*);
        void onCustomColor(cocos2d::CCObject*);
        void onToggleLight(cocos2d::CCObject*);
        void onMode(cocos2d::CCObject*);
        void onChooseFolder(cocos2d::CCObject*);
        void onToggleMuffle(cocos2d::CCObject*);
        void onToggleReactive(cocos2d::CCObject*);
        void onToggleThumbnails(cocos2d::CCObject*);
        void onToggleSwapBackgrounds(cocos2d::CCObject*);
        void onToggleUpdates(cocos2d::CCObject*);
        void onReportBug(cocos2d::CCObject*);

        void applyAccent(unsigned rgb);

        float X(float designX) const { return designX * m_s; }
        float Y(float designTop) const { return m_contentH - designTop * m_s; }

        float m_s = 1.f;
        cocos2d::CCSize m_size;
        float m_contentH = 0.f;
        int m_screen = ScreenHome;
        geode::ScrollLayer* m_scroll = nullptr;
        cocos2d::CCLabelBMFont* m_volLabel = nullptr; // updated live while the slider moves
        cocos2d::CCLabelBMFont* m_pulseLabel = nullptr;
        cocos2d::CCLabelBMFont* m_opacityLabel = nullptr;
        cocos2d::CCLabelBMFont* m_offsetLabel = nullptr;
        // A one-line label that is re-filled in place: base scale + maximum width, colour per state.
        struct Line {
            cocos2d::CCLabelBMFont* label = nullptr;
            float baseScale = 1.f;
            float maxWidth = 0.f;
        };
        Line m_accountLine;   // Account: "Signed in as <name>" / "Log in to GD ..."
        Line m_verifyLine;    // Account: "Verified with Argon" / "Not verified yet" / progress / error
        Line m_publishLine;   // Account: last publish / delete result
        cocos2d::CCMenuItem* m_verifyItem = nullptr; // "Verify now" (hidden while verified or verifying)
        bool m_shownAutoPublish = true;              // what the switch on screen shows (the listener rebuilds on a change)
        std::function<void(int)> m_onScreen;
        std::function<void()> m_onTheme;
    };
}
