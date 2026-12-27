#pragma once

#include "../data/GDUsers.hpp"
#include "../data/Pointercrate.hpp"
#include "../data/ProfileService.hpp"
#include "PlayerRow.hpp"

#include <Geode/Geode.hpp>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace atlas {
    // The List tab: the Pointercrate demon list (Main 1-75, Extended 76-150, Legacy 151+, 50 per page) and the
    // "Player List" sub-tab (Pointercrate top 100 players, each resolved to a GD account one request at a time).
    // Full page width (background #0E0F12), vertically scrollable. The content is laid out in a 1080-wide design
    // space (the 1280x720 mockup minus the 200 px sidebar) and multiplied by s = pageWidth / 1080.
    class ListPage : public cocos2d::CCNode {
    public:
        // `size` is the page area, `unit` is unused (kept so every page is created the same way).
        static ListPage* create(cocos2d::CCSize size, float unit);

        enum Tab : int { TabMain, TabExtended, TabLegacy, TabPlayers, TabCount };

    protected:
        bool init(cocos2d::CCSize size, float unit);

        // Rebuilds everything from the caches (cheap, no network) and starts a refresh if one is due.
        void rebuild(bool toTop);
        void rebuildLater(bool toTop);
        void requestData();
        void fetch(bool legacy);

        cocos2d::CCLabelBMFont* addHeader(std::string const& subtitle, std::string const& right);
        void addTabs(float top);
        void addRow(pointercrate::ListedDemon const& d, float top);
        void addMessage(float top, std::string const& text, bool retry);
        void addPager(float top, int page, int pages);
        void setPlayLoading(int levelID, bool loading);

        // ---- Player List tab ----
        // One row of the top 100. `state` is Pending until the GD lookup answered; the nodes below are updated in place
        // (applyPlayer) when it does, the page is never rebuilt for a result.
        struct PlayerRow {
            enum State { Pending, Found, NotFound } state = Pending;
            bool failed = false;               // the lookup failed this session (network); stays Pending, not retried
            pointercrate::RankedPlayer pc;
            std::string gdName;                // stripped of the clan tag
            profile::ViewedPlayer player;      // valid when Found
            ui::PlayerRowParts parts;          // card, icon, line and buttons (current build)
            cocos2d::CCNode* badge = nullptr;      // small Atlas logo: this player has an Atlas server profile
        };

        void rebuildPlayers(bool toTop);
        void addPlayerRow(size_t index, float top);
        void applyPlayer(size_t index, gdusers::Result const& result);
        void addBadge(size_t index);   // idempotent; only when a Found server profile is cached for the player
        void refreshBadges();          // batch GET /v1/profiles for the resolved account ids, then badge the rows
        void updateProgress();
        void fetchTop();
        void startResolving();
        void stopResolving();
        void onResolveTick(float dt);
        void resolveNext();
        void onLookupDone(std::string const& name, gdusers::Result const& result);
        void onGDProfile(cocos2d::CCObject*);
        void onAtlasPlayer(cocos2d::CCObject*);

        void onTab(cocos2d::CCObject*);
        void onLevel(cocos2d::CCObject*);
        void onPlay(cocos2d::CCObject*);
        void onLoadTimeout(float dt);
        void onRetry(cocos2d::CCObject*);
        void onPrev(cocos2d::CCObject*);
        void onNext(cocos2d::CCObject*);

        float X(float designX) const { return designX * m_s; }
        float Y(float designTop) const { return m_contentH - designTop * m_s; }

        float m_s = 1.f;
        cocos2d::CCSize m_size;
        float m_contentH = 0.f;
        geode::ScrollLayer* m_scroll = nullptr;

        int m_tab = TabMain;
        int m_legacyPage = 0;
        bool m_waiting[2] = {false, false};     // a refresh callback is pending ([0] main + extended, [1] legacy)
        int m_loadingID = 0;                    // level whose "Play Level" button shows the loading state
        std::unordered_set<int> m_beaten;       // completed online demons (level ids) of the current build
        std::unordered_map<int, ::CCMenuItemSpriteExtra*> m_playButtons; // current build only, cleared on rebuild

        // Player List state (rows are rebuilt with the page; the resolve queue survives rebuilds of the same tab)
        std::vector<PlayerRow> m_prows;
        cocos2d::CCLabelBMFont* m_progress = nullptr; // header "GD accounts" label of the current build
        float m_progressScale = 1.f;
        bool m_topWaiting = false;     // a fetchTop100 callback is pending
        bool m_topFailed = false;      // the last top-100 refresh of this page failed
        bool m_resolving = false;      // the queue is running (only while the Player List tab is shown)
        bool m_inFlight = false;       // a getGJUsers20 request is out (never two at once)
        int m_failStreak = 0;          // consecutive failed lookups; 3 aborts the run (offline / rate-limited)
        size_t m_cursor = 0;           // next row the queue looks at
    };
}
