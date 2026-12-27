#include "LevelSearchPopup.hpp"
#include "Theme.hpp"
#include "../data/GDDL.hpp"
#include "../data/HardestCheck.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    namespace {
        constexpr float kW = 400.f;
        constexpr float kH = 396.f;
        constexpr float kRowW = 360.f;
        constexpr float kRowH = 24.f;
        constexpr float kRowStride = 26.f;
        constexpr size_t kNameMax = 22; // GDDL mod's level-name field limit (SearchObject.h: TextSearchSetting "name", "", 22)

        std::string trim(std::string s) {
            auto notSpace = [](unsigned char c) { return !std::isspace(c); };
            s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
            s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
            return s;
        }

        // GDDL tier ranges -> GJDifficulty demon value (same table as GoalsPage); every GDDL level is a demon.
        int difficultyForTier(int tier) {
            if (tier <= 0) return 0;
            if (tier <= 5) return 7;
            if (tier <= 10) return 8;
            if (tier <= 15) return 6;
            if (tier <= 20) return 9;
            return 10;
        }

        bool allDigits(std::string const& s) {
            return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        }
    }

    LevelSearchPopup* LevelSearchPopup::create(std::string title, std::function<void(gddl::SearchHit const&)> onPick) {
        auto ret = new LevelSearchPopup();
        if (ret->init(std::move(title), std::move(onPick))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool LevelSearchPopup::init(std::string title, std::function<void(gddl::SearchHit const&)> onPick) {
        if (!Popup::init(kW, kH)) return false;
        m_onPick = std::move(onPick);
        this->setTitle(title);

        m_input = TextInput::create(260.f, "Level name or ID", "chatFont.fnt");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(kNameMax);
        m_mainLayer->addChildAtPosition(m_input, Anchor::Top, {-44.f, -56.f});

        auto searchBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Search"), this,
            menu_selector(LevelSearchPopup::onSearch)
        );
        searchBtn->setScale(0.8f);
        m_buttonMenu->addChildAtPosition(searchBtn, Anchor::Top, {128.f, -56.f});

        m_status = CCLabelBMFont::create("Type a level name or ID", "chatFont.fnt");
        m_status->setScale(0.6f);
        m_status->setOpacity(170);
        m_mainLayer->addChildAtPosition(m_status, Anchor::Top, {0.f, -86.f});

        // Result rows are buttons in m_buttonMenu (tag 100 + index), removed again on every search.
        return true;
    }

    void LevelSearchPopup::setStatus(std::string const& text) {
        m_status->setString(text.c_str());
    }

    void LevelSearchPopup::onSearch(CCObject*) {
        std::string text = trim(m_input->getString());
        m_hits.clear();
        this->showHits();
        if (text.empty()) return this->setStatus("Type a level name or ID");

        gddl::SearchParams params;
        params.limit = static_cast<int>(kMaxResults);
        if (allDigits(text)) {
            // Level ID: ask GDDL for exactly that id (gives the name and tier the same way a name search does).
            if (text.size() > 9) return this->setStatus("That ID is too long");
            int id = std::atoi(text.c_str());
            if (id <= 3) return this->setStatus("Official levels cannot be used");
            params.minID = id;
            params.maxID = id;
        } else {
            params.name = text.substr(0, kNameMax);
            params.sort = "rating";
            params.sortDirection = "desc";
        }

        int request = ++m_request;
        this->setStatus("Searching...");
        WeakRef<LevelSearchPopup> weak = this;
        gddl::searchLevels(params, [weak, request](bool ok, std::vector<gddl::SearchHit> hits) {
            auto self = weak.lock();
            if (!self || self->m_request != request) return;
            if (!ok) return self->setStatus("Could not reach GDDL");
            if (hits.size() > kMaxResults) hits.resize(kMaxResults);
            self->m_hits = std::move(hits);
            self->showHits();
            self->setStatus(self->m_hits.empty() ? "No demons found on GDDL" : "Tap a level to choose it");
        });
    }

    void LevelSearchPopup::showHits() {
        // Remove the old rows (tag >= 100 marks them).
        std::vector<CCNode*> old;
        for (auto child : CCArrayExt<CCNode*>(m_buttonMenu->getChildren())) {
            if (child->getTag() >= 100) old.push_back(child);
        }
        for (auto node : old) node->removeFromParentAndCleanup(true);

        // The hits' tiers / exact ratings are stored first (the same data is stored when a row is picked) so the
        // POSSIBLE HARDEST check can compare them; the check's snapshot is then rebuilt once, not once per row.
        for (auto const& hit : m_hits) {
            if (hit.tier > 0) gddl::storeTier(hit.id, hit.tier, hit.rating > 0.0 ? std::optional<double>(hit.rating) : std::nullopt);
        }
        hardest::invalidate();

        for (size_t i = 0; i < m_hits.size(); i++) {
            auto const& hit = m_hits[i];
            auto row = CCNode::create();
            row->setContentSize({kRowW, kRowH});
            row->addChild(th::panel({kRowW, kRowH}, th::pal().inset, th::pal().borderField), 0);

            std::string name = hit.name.empty() ? fmt::format("Level {}", hit.id) : hit.name;
            auto nameLabel = th::label(name, "bigFont.fnt", 1.f, th::pal().textHi);
            nameLabel->setScale(15.f / th::lineHeight("bigFont.fnt"));
            nameLabel->setAnchorPoint({0.f, 0.5f});
            nameLabel->setPosition({8.f, kRowH / 2.f});
            std::string tier = hit.tier > 0 ? fmt::format("Tier {}", hit.tier) : "no tier";
            auto tierLabel = th::label(tier, "chatFont.fnt", 1.f, th::pal().textDim);
            tierLabel->setScale(13.f / th::lineHeight("chatFont.fnt"));
            tierLabel->setAnchorPoint({1.f, 0.5f});
            tierLabel->setPosition({kRowW - 8.f, kRowH / 2.f});
            // "POSSIBLE HARDEST" tag in the row's top-right corner; the tier label then sits left of it.
            float tagRoom = 0.f;
            if (hardest::check(hit.id, difficultyForTier(hit.tier)) == hardest::Verdict::PossibleHardest) {
                tagRoom = th::cornerTag(row, {kRowW, kRowH}, 2.f, 0.6f, 100.f) + 2.f;
                tierLabel->setPositionX(kRowW - 8.f - tagRoom);
            }
            float tierW = tierLabel->getContentSize().width * tierLabel->getScale();
            th::fitWidth(nameLabel, std::max(40.f, kRowW - 16.f - tierW - 8.f - tagRoom));
            row->addChild(nameLabel, 1);
            row->addChild(tierLabel, 1);

            auto btn = CCMenuItemSpriteExtra::create(row, this, menu_selector(LevelSearchPopup::onRow));
            btn->setTag(100 + static_cast<int>(i));
            m_buttonMenu->addChildAtPosition(btn, Anchor::Top, {0.f, -112.f - kRowH / 2.f - static_cast<float>(i) * kRowStride});
        }
    }

    void LevelSearchPopup::onRow(CCObject* sender) {
        int index = static_cast<CCNode*>(sender)->getTag() - 100;
        if (index < 0 || index >= static_cast<int>(m_hits.size())) return;
        auto hit = m_hits[index];
        auto cb = m_onPick;
        this->onClose(nullptr);
        if (cb) cb(hit);
    }
}
