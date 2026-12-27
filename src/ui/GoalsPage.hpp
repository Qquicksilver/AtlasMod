#pragma once

#include "../data/Goals.hpp"

#include <Geode/Geode.hpp>
#include <string>
#include <unordered_set>

namespace atlas {
    // The Goals tab: Target Level, the current yearly goal, the "set goal" panel and past goals.
    // Full page width (background #0E0F12), vertically scrollable. The content is laid out in a 1080-wide design
    // space (the 1280x720 mockup minus the 200 px sidebar) and multiplied by s = pageWidth / 1080.
    class GoalsPage : public cocos2d::CCNode {
    public:
        // `size` is the page area, `unit` is unused (kept so every page is created the same way).
        static GoalsPage* create(cocos2d::CCSize size, float unit);

    protected:
        bool init(cocos2d::CCSize size, float unit);

        // Everything the target section shows.
        struct TargetView {
            int id = 0;
            std::string name;
            std::string desc;
            bool haveLevel = false;   // GJGameLevel available (saved by GD or downloaded)
            bool loading = false;     // download in flight
            int difficulty = 0;       // GJDifficulty demon value 6..10, 0 = unknown
            int tier = -1;            // GDDL tier, -1 = not known yet, 0 = GDDL has none
            int attempts = 0;
            int normal = 0;
            int practice = 0;
            bool played = false;
        };

        enum class SetMode { None, Current, Next };

        void rebuild(bool firstBuild);
        void rebuildLater();
        void requestLookups();
        TargetView targetView();

        void addHeader();
        void addTarget(float top, float h, TargetView const& t);
        void addCurrent(float top, float h, goals::Goal const* goal);
        void addSetPanel(float top, float h, int year, goals::Goal const* next);
        void addPast(float top, float h, std::vector<goals::Goal> const& past);

        void onChangeTarget(cocos2d::CCObject*);
        void onPlay(cocos2d::CCObject*);
        void onLoadTimeout(float dt);
        void onChangeGoal(cocos2d::CCObject*);
        void onCancelEdit(cocos2d::CCObject*);
        void onPickKind(cocos2d::CCObject*);
        void onTierStep(cocos2d::CCObject*);
        void onSearchLevel(cocos2d::CCObject*);
        void onSetGoal(cocos2d::CCObject*);

        float X(float designX) const { return designX * m_s; }
        float Y(float designTop) const { return m_contentH - designTop * m_s; }

        float m_s = 1.f;
        cocos2d::CCSize m_size;
        float m_contentH = 0.f;
        geode::ScrollLayer* m_scroll = nullptr;

        // data of the current build
        goals::Today m_today;
        goals::Summary m_sum;
        SetMode m_mode = SetMode::None;
        int m_setYear = 0;

        // target level metadata
        geode::Ref<GJGameLevel> m_targetLevel;   // result of our own download
        int m_targetRequested = 0;               // level id whose download was started
        int m_targetPending = 0;                 // level id whose download is still in flight
        std::unordered_set<int> m_tierRequested; // ids whose GDDL tier was requested this session
        int m_loadingID = 0;                     // level whose "Play Level" shows the loading state

        // background lookups for tiers of new completions
        bool m_fetching = false;
        bool m_fetchTried = false;

        // "set goal" panel state
        bool m_editing = false;                  // "Change goal" pressed: the panel edits the current year's goal
        goals::Kind m_pickKind = goals::Kind::Tier;
        int m_pickTier = 1;
        bool m_pickTierAuto = true;              // follow the suggestion until the player uses - / +
        int m_pickLevelID = 0;
        std::string m_pickLevelName;
        int m_pickLevelTier = 0;
    };
}
