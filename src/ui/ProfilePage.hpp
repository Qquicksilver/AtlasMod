#pragma once

#include "../data/AtlasServer.hpp"
#include "../data/Pointercrate.hpp"
#include "../data/ProfileService.hpp"

#include <Geode/Geode.hpp>
#include <functional>
#include <optional>
#include <vector>

namespace atlas {
    // The Profile tab: black background (with ash if the player is on Pointercrate)
    // and a scrollable 760-unit column.
    class ProfilePage : public cocos2d::CCNode {
    public:
        // `size` is the main area, `unit` converts 1280x720 design pixels to GD units.
        // `openAdvisor` switches the sidebar to the Advisor tab (the "Open Advisor for details" button).
        // `viewed` = viewer mode: another player's profile built only from that data (nametag + chips, nothing local).
        static ProfilePage* create(cocos2d::CCSize size, float unit, std::function<void()> openAdvisor = nullptr,
                                   std::optional<profile::ViewedPlayer> viewed = std::nullopt);

    protected:
        bool init(cocos2d::CCSize size, float unit);

        // Rebuilds everything from local data + caches (cheap, no network).
        void rebuild(bool firstBuild);

        // Viewer mode + Atlas server: this player's server profile (cache first, then GET /v1/profile/{id}).
        enum class SrvState { None, Loading, Found, NotFound, Unreachable };
        void startServerLookup();
        void onServerResult(server::ProfileResult const& result);
        float contentHeight() const;
        // Full sections: a found profile that is not limited. Limited = private / closed seen without access.
        bool viewingAtlasProfile() const { return m_viewed && m_srvState == SrvState::Found && !m_srv.limited; }
        bool viewingLimited() const { return m_viewed && m_srvState == SrvState::Found && m_srv.limited; }
        void updateBackground();

        // Sections (all take design-pixel coordinates measured from the top of the column)
        void addHeader();
        void addLimitedNote();
        void addChips();
        void addSkillchart();
        void refreshSkillchart(); // rebuilds only the skillchart section

        // Viewer: a server profile without skill values gets its web from the player's hardest levels. Missing GDDL
        // tiers / tags are looked up once per page, one request at a time.
        enum class FillState { Idle, Loading, Done };
        void startSkillFill();
        void fillStep();
        void addTopThree();
        void addAbout();

        // Small builders
        cocos2d::CCNode* makeChip(std::string const& text, bool highlighted, float& outWidth);
        cocos2d::CCNode* makeThumbPlaceholder(cocos2d::CCSize size);
        void addCard(int index, profile::TopCard const& card);

        void onEditAbout(cocos2d::CCObject*);
        void onOpenAdvisor(cocos2d::CCObject*);

        float X(float designX) const { return designX * m_u; }
        float Y(float designTop) const { return m_contentH - designTop * m_u; }

        float m_u = 1.f;
        cocos2d::CCSize m_size;
        float m_colW = 0.f;
        float m_contentH = 0.f;
        geode::ScrollLayer* m_scroll = nullptr;
        cocos2d::CCNode* m_background = nullptr; // full-screen: page colour (non-reactive) + rank backdrop
        int m_backgroundKey = -1;               // RankBracket the backdrop was built for
        profile::Snapshot m_snap;
        std::function<void()> m_openAdvisor;
        std::optional<profile::ViewedPlayer> m_viewed;
        SrvState m_srvState = SrvState::None;  // None = not viewing / no account id
        server::Profile m_srv;                 // valid when m_srvState == Found
        FillState m_fillState = FillState::Idle;
        std::vector<int> m_fillQueue;          // level ids still to look up (at most 3)
    };
}
