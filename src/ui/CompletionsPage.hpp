#pragma once

#include "../data/CompletionsRule.hpp"
#include "../data/Pointercrate.hpp"
#include "../data/ProfileService.hpp"

#include <Geode/Geode.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>

#include <unordered_map>
#include <vector>

namespace atlas {
    // The Completions tab: every beaten demon of the save with its attempts, the skills it can affect and a "Disable"
    // checkbox (data/Completions). Full page width, 1080-wide design space like the List page.
    //
    // The list is virtual: a player can have more than 1000 demons, so only the rows in (and just around) the view
    // exist. update() adds and removes them while the page scrolls. GDDL tiers and tags come from the cache; missing
    // ones are asked for only for rows on screen, one request at a time, with a growing pause after failures.
    // Names GD's save no longer has are asked from GD (data/LevelNames) for every demon, rows on screen first, so search
    // and Abc order work; what GD does not have any more is asked from GDDL for rows on screen.
    //
    // The header (title, sort, search field) is built once, so typing is never interrupted; only the body below it is
    // rebuilt.
    class CompletionsPage : public cocos2d::CCNode {
    public:
        static CompletionsPage* create(cocos2d::CCSize size, float unit);

    protected:
        struct Item {
            profile::LocalDemon demon;
            std::string thumbUrl;
            int pcPosition = 0;
            std::string lower; // name in lower case, for the search
        };

        // The nodes of one existing row that change after it was built.
        struct Row {
            cocos2d::CCNode* node = nullptr;     // child of the content layer
            cocos2d::CCNode* thumbBox = nullptr; // placeholder; the image is added once the row stayed for a moment
            cocos2d::CCNode* info = nullptr;     // meta line + web node pills (redrawn when data arrives)
            float age = 0.f;
            bool thumbAdded = false;
        };

        bool init(cocos2d::CCSize size, float unit);
        void update(float dt) override;

        void loadDemons();
        void sortItems();
        std::vector<size_t> filtered() const; // indexes of m_items that match the search
        void buildTop();                      // title, subtitle, search field (once)
        void buildSort();                     // the segmented control
        // Rebuilds the body. `keepScroll` = stay at the same distance from the top.
        void rebuild(bool keepScroll);
        void addBody();
        void addTooltip();
        void removeTooltip();
        void syncRows();
        void buildRow(size_t index);
        void fillInfo(size_t index, Row& row);
        void addThumb(size_t index, Row& row);
        void refreshRow(int levelID);

        void fetchNames();          // one GD batch: rows on screen first
        void applyNames();          // names that arrived are put into the rows
        bool namePending(int levelID) const;
        void fetchNext();
        void onFetched(int levelID, bool ok);

        void onSort(cocos2d::CCObject* sender);
        void onInfo(cocos2d::CCObject*);
        void onCloseTooltip(cocos2d::CCObject*);
        void onClearSearch(cocos2d::CCObject*);
        void onToggle(cocos2d::CCObject* sender);

        float X(float designX) const { return designX * m_s; }
        float Y(float designTop) const { return m_contentH - designTop * m_s; }

        float m_s = 1.f;
        cocos2d::CCSize m_size;
        float m_contentH = 0.f;
        geode::ScrollLayer* m_scroll = nullptr;
        cocos2d::CCNode* m_tooltip = nullptr;
        float m_tooltipScroll = 0.f;

        completions::rule::Sort m_sort = completions::rule::Sort::Difficulty;
        std::vector<Item> m_items; // all demons, display order
        std::vector<size_t> m_view; // indexes into m_items that are shown (all, or the search matches)
        std::unordered_map<size_t, Row> m_rows; // index into m_view -> existing row

        cocos2d::CCNode* m_top = nullptr;      // header (persistent)
        cocos2d::CCNode* m_body = nullptr;     // everything below (rebuilt)
        cocos2d::CCNode* m_sortBox = nullptr;
        cocos2d::CCLabelBMFont* m_sub = nullptr;
        float m_subScale = 1.f;
        geode::TextInput* m_input = nullptr;
        cocos2d::CCNode* m_clear = nullptr;    // the (x) button
        std::string m_query;                   // search key, never saved
        bool m_queryDirty = false;

        int m_nameRevision = 0;
        int m_nameFailures = 0;                // in a row; 2 = this page stops asking GD
        float m_nameWait = 0.f;
        bool m_namesChanged = false;
        bool m_resorted = false;               // the one Abc re-sort after the background pass
        std::unordered_map<int, int> m_tiers;    // cached GDDL tiers (0 = GDDL has none)
        std::unordered_map<int, double> m_ratings;

        float m_wait = 0.f;   // seconds until the next GDDL request may start
        int m_failures = 0;   // in a row; kMaxConsecutiveFailures = this page stops asking
    };
}
