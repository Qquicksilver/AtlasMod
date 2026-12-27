#include "PlayerRow.hpp"
#include "AtlasLayer.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"

#include <algorithm>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas::ui {
    namespace {
        constexpr float kButtonD = 50.f;   // GD profile / Atlas button diameter
        constexpr float kButtonGap = 12.f;
        constexpr float kRightPad = 20.f;
        constexpr float kLine = 1.2f;      // design sizes are CSS-like font sizes; labelPx wants a line height
        constexpr float kIconSelfScale = 0.7f / 30.f; // a cube is ~30 GD units tall at scale 1 (as in ProfilePage)

        // Dark translucent disc over a round button sprite = "disabled" look. Returns the disc so it can be removed.
        CCNode* addDim(CCNode* target) {
            auto cs = target->getContentSize();
            auto disc = CCDrawNode::create();
            disc->drawCircle(CCPoint{cs.width / 2.f, cs.height / 2.f}, std::min(cs.width, cs.height) * 0.5f,
                             th::pm(0x000000, 0.62f), 0.f, ccc4f(0.f, 0.f, 0.f, 0.f), 48);
            target->addChild(disc, 50);
            return disc;
        }

        // GD's own profile button (the one the main menu shows). Frame name: GJ_profileButton_001.png (from GD's
        // resources, not visible in the bindings / Geode headers). Missing frame -> a plain "GD" disc.
        CCNode* profileSprite(float size, float s) {
            constexpr char const* kFrame = "GJ_profileButton_001.png";
            if (CCSpriteFrameCache::sharedSpriteFrameCache()->spriteFrameByName(kFrame)) {
                if (auto spr = CCSprite::createWithSpriteFrameName(kFrame)) return spr;
            }
            auto node = CCNode::create();
            node->setContentSize({size, size});
            node->addChild(th::rounded({size, size}, th::pal().pillBg), 0);
            auto l = th::labelPx("GD", "bigFont.fnt", 18.f, s, th::pal().pillText);
            th::fitWidth(l, size * 0.8f);
            l->setPosition({size / 2.f, size / 2.f});
            node->addChild(l, 1);
            return node;
        }

        void removeDim(CCNode*& dim) {
            if (!dim) return;
            dim->removeFromParentAndCleanup(true);
            dim = nullptr;
        }
    }

    PlayerRowParts buildPlayerRow(PlayerRowSpec const& spec) {
        PlayerRowParts parts;
        float s = spec.s;
        float rowW = spec.width * s, rowH = spec.height * s;

        auto row = th::panel({rowW, rowH}, th::pal().panel, spec.highlight ? th::pal().borderHi : th::pal().border);
        parts.row = row;

        // icon area (placeholder = dim empty circle)
        parts.iconBox = spec.iconBox * s;
        parts.iconHolder = CCNode::create();
        parts.iconHolder->setContentSize({parts.iconBox, parts.iconBox});
        parts.iconHolder->setAnchorPoint({0.f, 0.f});
        parts.iconHolder->setPosition({spec.iconX * s, (rowH - parts.iconBox) / 2.f});
        row->addChild(parts.iconHolder, 3);
        {
            auto ph = CCDrawNode::create();
            float radius = parts.iconBox * 0.36f;
            ph->drawCircle(CCPoint{parts.iconBox / 2.f, parts.iconBox / 2.f}, radius, th::c4f(th::pal().inset),
                           std::max(1.f, s), th::c4f(th::pal().borderSoft), 40);
            parts.iconHolder->addChild(ph, 0);
            parts.placeholder = ph;
        }

        // buttons (right side): GD profile, then Atlas
        float atlasX = spec.width - kRightPad - kButtonD / 2.f;
        float gdX = atlasX - kButtonD - kButtonGap;
        float textX = spec.iconX + spec.iconBox + 16.f;
        parts.textMaxW = ((gdX - kButtonD / 2.f) - 16.f - textX) * s;

        parts.nameLabel = th::labelPx(spec.name, "bigFont.fnt", spec.namePx * kLine, s, th::pal().textStrong);
        parts.nameLabel->setAnchorPoint({0.f, 0.5f});
        parts.nameLabel->setPosition({textX * s, rowH - spec.nameTop * s});
        th::fitWidth(parts.nameLabel, parts.textMaxW);
        row->addChild(parts.nameLabel, 3);

        parts.sub = th::labelPx(" ", "chatFont.fnt", 12.f * kLine, s, th::pal().textMuted);
        parts.sub->setAnchorPoint({0.f, 0.5f});
        parts.sub->setPosition({textX * s, rowH - spec.subTop * s});
        row->addChild(parts.sub, 3);
        parts.subScale = parts.sub->getScale();

        auto menu = ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({rowW, rowH});
        row->addChild(menu, 6);

        float d = kButtonD * s;
        {
            auto spr = profileSprite(d, s);
            auto btn = CCMenuItemSpriteExtra::create(spr, spec.target, spec.onGD);
            float sc = d / std::max(1.f, spr->getContentSize().width);
            btn->setScale(sc);
            btn->m_baseScale = sc;
            btn->setTag(spec.tag);
            btn->setPosition({gdX * s, rowH / 2.f});
            btn->setEnabled(false);
            parts.gdDim = addDim(spr);
            menu->addChild(btn);
            parts.gdBtn = btn;
        }
        {
            auto btn = createAtlasButton(spec.target, spec.onAtlas);
            float sc = d / std::max(1.f, btn->getContentSize().width);
            btn->setScale(sc);
            btn->m_baseScale = sc;
            btn->setTag(spec.tag);
            btn->setPosition({atlasX * s, rowH / 2.f});
            btn->setEnabled(false);
            if (auto img = btn->getNormalImage()) parts.atlasDim = addDim(img);
            menu->addChild(btn);
            parts.atlasBtn = btn;
        }
        return parts;
    }

    void setPlayerLine(PlayerRowParts& parts, std::string const& line) {
        if (!parts.sub) return;
        parts.sub->setString(line.empty() ? " " : line.c_str());
        parts.sub->setScale(parts.subScale);
        th::fitWidth(parts.sub, parts.textMaxW);
    }

    void enableGDButton(PlayerRowParts& parts) {
        if (parts.gdBtn) parts.gdBtn->setEnabled(true);
        removeDim(parts.gdDim);
    }

    void showPlayer(PlayerRowParts& parts, profile::ViewedPlayer const& v) {
        if (parts.iconHolder && !parts.icon) {
            auto gm = GameManager::sharedState();
            auto player = SimplePlayer::create(1); // valid cube frame; the real icon is set below
            // GD 2.2 loads icon textures on demand; harmless if already loaded.
            gm->loadIcon(v.iconID, (int)v.iconType, player->m_iconRequestID);
            player->updatePlayerFrame(v.iconID, static_cast<IconType>(v.iconType));
            player->setColor(gm->colorForIdx(v.color1));
            player->setSecondColor(gm->colorForIdx(v.color2));
            if (v.glow) player->setGlowOutline(gm->colorForIdx(v.glowColor));
            else player->disableGlowOutline();
            player->setScale(parts.iconBox * kIconSelfScale);
            player->setPosition({parts.iconBox / 2.f, parts.iconBox / 2.f});
            parts.iconHolder->addChild(player, 1);
            parts.icon = player;
            if (parts.placeholder) {
                parts.placeholder->removeFromParentAndCleanup(true);
                parts.placeholder = nullptr;
            }
        }
        enableGDButton(parts);
        if (parts.atlasBtn) parts.atlasBtn->setEnabled(true);
        removeDim(parts.atlasDim);
    }

    void openGDProfile(int accountID) {
        if (accountID <= 0) return;
        // Added to the running scene (the Atlas scene) on top of everything; its Atlas button (main.cpp ProfilePage
        // hook) still works from there. `own` is what GD itself passes for the logged-in account.
        auto mine = GJAccountManager::sharedState()->m_accountID;
        if (auto page = ::ProfilePage::create(accountID, mine > 0 && accountID == mine)) page->show();
    }
}
