#pragma once

#include "../data/Skills.hpp"

#include <Geode/Geode.hpp>
#include <array>
#include <vector>

namespace atlas {
    // The Advisor tab: skill web, recommended levels (comfort / weakness) and best / weak skillsets.
    // Full page width (background #0E0F12), vertically scrollable. The content is laid out in an
    // 880-wide design space and multiplied by s = pageWidth / 880, so it always fills the width.
    class AdvisorPage : public cocos2d::CCNode {
    public:
        // `size` is the page area, `unit` converts 1280x720 design pixels to GD units (unused by the layout,
        // kept so every page is created the same way).
        static AdvisorPage* create(cocos2d::CCSize size, float unit);

    protected:
        bool init(cocos2d::CCSize size, float unit);

        // Rebuilds everything from the caches (cheap, no network) and starts missing recommendation lookups.
        void rebuild(bool firstBuild);
        void rebuildLater();
        void requestMissing();

        void addHeader();
        void addWeb(float top);
        void addColumn(int column, float left, float top, float width);
        void addSkillsets(bool best, float left, float top, float width);

        void onTab(cocos2d::CCObject*);
        void onLevel(cocos2d::CCObject*);
        void onPlay(cocos2d::CCObject*);
        void onLoadTimeout(float dt);

        float X(float designX) const { return designX * m_s; }
        float Y(float designTop) const { return m_contentH - designTop * m_s; }

        struct TabState {
            int status = 0; // 0 = not requested, 1 = loading, 2 = done
            std::vector<skills::Rec> recs;
        };

        float m_s = 1.f;
        cocos2d::CCSize m_size;
        float m_contentH = 0.f;
        geode::ScrollLayer* m_scroll = nullptr;
        int m_loadingID = 0; // level whose "Play Level" button shows the loading state
        skills::Web m_web;
        std::array<std::array<TabState, skills::kTabCount>, 2> m_tabs; // [column][difficulty tab]
        std::array<int, 2> m_selected = {4, 4};
        std::array<bool, 2> m_picked = {false, false}; // the player chose a tab, stop following the default
    };
}
