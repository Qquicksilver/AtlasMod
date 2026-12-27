// "POSSIBLE HARDEST" tag outside Atlas (informative only): GD's level list rows (LevelCell, top-right corner) and the
// play-level screen (LevelInfoLayer, beside the title). Both are placed against the bounds of the nodes that are really
// there, so the tag covers nothing (progress percent, completed icon, View button, other mods' nodes). Cache-only for
// the rows; the info screen may fetch ONE GDDL tier.
#include <Geode/Geode.hpp>
#include <Geode/modify/LevelCell.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "../data/GDDL.hpp"
#include "../data/HardestCheck.hpp"
#include "../ui/Theme.hpp"

using namespace geode::prelude;
namespace th = atlas::theme;

namespace {
    // Node IDs (geode.node-ids): LevelCell "main-layer", "main-menu", "level-name", "view-button", "percentage-label",
    // "completed-icon" (NodeIDs src/LevelCell.cpp); LevelInfoLayer "title-label" (LevelInfoLayer.cpp).
    // Node IDs' hooks run at VeryEarlyPost (the innermost), so their IDs exist when our post-original code runs.

    // Bounding boxes (in `space` coordinates) of everything visible under `node`. Containers are walked into; sprites,
    // labels, menu items and childless nodes count as themselves. Boxes larger than `maxW` x `maxH` are backgrounds.
    void collectBoxes(CCNode* node, CCNode* space, float maxW, float maxH, std::vector<CCRect>& out) {
        if (node->getChildrenCount() == 0) return;
        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
            if (!child->isVisible()) continue;
            auto size = child->getContentSize();
            bool empty = size.width <= 0.f || size.height <= 0.f;
            bool solid = typeinfo_cast<CCSprite*>(child) || typeinfo_cast<CCLabelBMFont*>(child) ||
                         typeinfo_cast<CCMenuItem*>(child) || child->getChildrenCount() == 0;
            if (empty || !solid) {
                collectBoxes(child, space, maxW, maxH, out);
                continue;
            }
            CCPoint a = space->convertToNodeSpace(child->convertToWorldSpace(CCPoint{0.f, 0.f}));
            CCPoint b = space->convertToNodeSpace(child->convertToWorldSpace(CCPoint{size.width, size.height}));
            CCRect box(std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y));
            if (box.size.width > maxW || box.size.height > maxH) continue;
            out.push_back(box);
        }
    }

    bool isFree(CCRect const& rect, std::vector<CCRect> const& boxes) {
        return std::none_of(boxes.begin(), boxes.end(), [&](CCRect const& box) { return rect.intersectsRect(box); });
    }

    void addCellTag(LevelCell* cell) {
        auto mainLayer = cell->m_mainLayer;
        if (!mainLayer) return;
        if (auto old = mainLayer->getChildByID("possible-hardest-tag"_spr)) old->removeFromParent();

        // Compact lists (and local / editor levels, which are never demons here) are skipped.
        if (!cell->m_level || cell->m_compactView) return;
        if (atlas::hardest::checkLevel(cell->m_level) != atlas::hardest::Verdict::PossibleHardest) return;

        float cellW = cell->m_width, cellH = cell->m_height;
        if (cellW <= 0.f || cellH <= 0.f) return;

        // Everything in the cell, main-menu buttons included (main-menu is a child of main-layer or of the cell).
        std::vector<CCRect> boxes;
        collectBoxes(mainLayer, mainLayer, cellW * 0.6f, cellH * 0.85f, boxes);
        if (auto menu = cell->m_mainMenu; menu && menu->getParent() != mainLayer) {
            collectBoxes(menu, mainLayer, cellW * 0.6f, cellH * 0.85f, boxes);
        }

        // Top-right corner, shrinking until nothing is covered; no room at all = no tag.
        float base = std::clamp(cellH * 0.15f, 9.f, 13.f) / 20.f; // the tag is 20 design px high at scale 1
        for (float factor : {1.f, 0.85f, 0.7f, 0.6f}) {
            auto tag = th::possibleHardestTag(base * factor);
            auto size = tag->getContentSize();
            CCRect rect(cellW - 4.f - size.width, cellH - 3.f - size.height, size.width, size.height);
            if (!isFree(rect, boxes)) continue;
            tag->setID("possible-hardest-tag"_spr);
            tag->setPosition({rect.origin.x + size.width / 2.f, rect.origin.y + size.height / 2.f});
            mainLayer->addChild(tag, 10);
            return;
        }
    }

    void updateInfoTag(LevelInfoLayer* layer, bool allowFetch) {
        if (auto old = layer->getChildByID("possible-hardest-tag"_spr)) old->removeFromParent();
        auto level = layer->m_level;
        if (!level) return;

        auto verdict = atlas::hardest::checkLevel(level);
        if (verdict == atlas::hardest::Verdict::Beaten) return;

        if (allowFetch && atlas::hardest::demonDifficultyOf(level) > 0) {
            // Tier (and exact rating) of THIS level only; the tag is added / updated when it arrives.
            WeakRef<LevelInfoLayer> weak = layer;
            atlas::hardest::fetchTierIfMissing(level->m_levelID.value(), [weak] {
                if (auto self = weak.lock()) updateInfoTag(self, false);
            });
        }
        if (verdict != atlas::hardest::Verdict::PossibleHardest) return;

        auto title = layer->getChildByID("title-label");
        if (!title) return;

        auto winSize = CCDirector::get()->getWinSize();
        auto titleSize = title->getScaledContentSize();
        auto anchor = title->getAnchorPoint();
        float left = title->getPositionX() - anchor.x * titleSize.width;
        float right = left + titleSize.width;
        float centerY = title->getPositionY() + (0.5f - anchor.y) * titleSize.height;

        std::vector<CCRect> boxes;
        collectBoxes(layer, layer, winSize.width * 0.7f, winSize.height * 0.5f, boxes);

        // Beside the title (the side with more room first), checked against every node; shrink, else no tag.
        bool rightFirst = winSize.width - right >= left;
        for (float factor : {1.f, 0.85f, 0.7f, 0.6f}) {
            for (bool useRight : {rightFirst, !rightFirst}) {
                auto tag = th::possibleHardestTag(0.65f * factor); // 13 units high at factor 1
                auto size = tag->getContentSize();
                float x = useRight ? right + 6.f : left - 6.f - size.width;
                if (x < 4.f || x + size.width > winSize.width - 4.f) continue;
                CCRect rect(x, centerY - size.height / 2.f, size.width, size.height);
                if (!isFree(rect, boxes)) continue;
                tag->setID("possible-hardest-tag"_spr);
                tag->setPosition({x + size.width / 2.f, centerY});
                layer->addChild(tag, title->getZOrder() + 1);
                return;
            }
        }
    }
}

// GD's level lists (search, saved, ...). loadFromLevel -> loadCustomLevelCell, so Node IDs' ids exist after the original.
class $modify(AtlasHardestCell, LevelCell) {
    void loadFromLevel(GJGameLevel* level) {
        LevelCell::loadFromLevel(level);
        addCellTag(this);
    }
};

// The play-level screen: tag on init, again when the level finished downloading (difficulty / ids may have changed).
class $modify(AtlasHardestInfo, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        updateInfoTag(this, true);
        return true;
    }

    void levelDownloadFinished(GJGameLevel* level) {
        LevelInfoLayer::levelDownloadFinished(level);
        updateInfoTag(this, true);
    }
};
