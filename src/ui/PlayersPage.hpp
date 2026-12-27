#pragma once

#include "PlayerRow.hpp"
#include "../data/GDUsers.hpp"
#include "../data/RecentPlayers.hpp"

#include <Geode/Geode.hpp>
#include <Geode/ui/TextInput.hpp>
#include <string>
#include <unordered_set>
#include <vector>

namespace atlas {
    // The Players tab: search any GD player by name (GDUsers: exact match on GD's server, cached), one result card, and
    // the last players found / opened here. Full page width, 1080-wide design space like the List tab. The search field
    // is created once; only the body below it is rebuilt (so typing is never interrupted).
    class PlayersPage : public cocos2d::CCNode {
    public:
        // `size` is the page area, `unit` is unused (kept so every page is created the same way).
        static PlayersPage* create(cocos2d::CCSize size, float unit);

    protected:
        bool init(cocos2d::CCSize size, float unit);

        enum class Search { Idle, EmptyQuery, Searching, Found, NotFound, Failed };

        struct RecentRow {
            recent::Entry entry;
            ui::PlayerRowParts parts;
            bool resolved = false;            // a lookup result was applied to this build of the row
            bool found = false;               // ... and it is this account: `player` is valid
            profile::ViewedPlayer player;
        };

        void buildTop();                      // title, search field, button (once)
        void rebuild(bool toTop);             // the body: search result + Recent
        void rebuildLater(bool toTop);
        float addResult(float top);           // returns the design height used
        float addMessage(float top, float h, std::string const& text);

        void search();                        // Search button / Enter
        void onSearchDone(gdusers::Result const& result);
        void updateAtlasLine();

        void applyRecent(size_t index, gdusers::Result const& result);
        void resolveRecent();                 // one GD lookup at a time for rows without cached data

        void onSearch(cocos2d::CCObject*);
        void onClear(cocos2d::CCObject*);
        void onGD(cocos2d::CCObject*);        // tag -1 = result card, else recent row index
        void onAtlas(cocos2d::CCObject*);

        float X(float designX) const { return designX * m_s; }
        float Y(float designTop) const { return m_contentH - designTop * m_s; }

        float m_s = 1.f;
        cocos2d::CCSize m_size;
        float m_contentH = 0.f;
        geode::ScrollLayer* m_scroll = nullptr;
        cocos2d::CCNode* m_top = nullptr;     // header + search field (persistent)
        cocos2d::CCNode* m_body = nullptr;    // everything below (rebuilt)
        geode::TextInput* m_input = nullptr;

        Search m_state = Search::Idle;
        profile::ViewedPlayer m_result;       // valid when m_state == Found
        std::string m_atlasLine;              // Atlas profile status of the result
        cocos2d::CCLabelBMFont* m_atlasLabel = nullptr;
        float m_atlasScale = 1.f;
        float m_atlasMaxW = 0.f;

        std::vector<RecentRow> m_rows;
        std::unordered_set<std::string> m_tried; // lookup keys already asked for by this page
        bool m_inFlight = false;
        int m_failStreak = 0;                 // 3 consecutive failures stop the recent lookups
    };
}
