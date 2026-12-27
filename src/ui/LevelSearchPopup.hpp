#pragma once

#include "../data/GDDL.hpp"

#include <Geode/Geode.hpp>
#include <functional>
#include <vector>

namespace atlas {
    // Popup used by the Goals tab: a text field for a level name or ID, a Search button and up to 10 results
    // (demons from GDDL). Tapping a result calls `onPick` and closes the popup.
    //   all digits -> level ID: GET /api/levels?minID=<id>&maxID=<id>&limit=10 (one hit, with name and tier)
    //   otherwise  -> GET /api/levels?name=<text>&limit=10&sort=rating&sortDirection=desc
    class LevelSearchPopup : public geode::Popup {
    public:
        static LevelSearchPopup* create(std::string title, std::function<void(gddl::SearchHit const&)> onPick);

    protected:
        bool init(std::string title, std::function<void(gddl::SearchHit const&)> onPick);
        void onSearch(cocos2d::CCObject*);
        void onRow(cocos2d::CCObject*);
        void setStatus(std::string const& text);
        void showHits();

        static constexpr size_t kMaxResults = 10;

        geode::TextInput* m_input = nullptr;
        cocos2d::CCLabelBMFont* m_status = nullptr;
        std::vector<gddl::SearchHit> m_hits;
        std::function<void(gddl::SearchHit const&)> m_onPick;
        int m_request = 0; // answers of older requests are ignored
    };
}
