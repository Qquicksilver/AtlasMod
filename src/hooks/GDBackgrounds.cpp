#include "GDBackgrounds.hpp"
#include "../data/Settings.hpp"
#include "../ui/ReactiveBackground.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/AppDelegate.hpp>

using namespace geode::prelude;

// How it works: one hook on AppDelegate::willSwitchToScene (every scene change; Geode also calls it for popScene) plus,
// only while the setting is on, a tick that looks at the running scene (layers built late, scenes changed some other way).
// ONLY the layer classes named in isMenu() are touched. Everything else (gameplay, editor, pause, loading, shops, vaults,
// the treasure room, The Tower with its painted background, Atlas itself, other mods' screens) is left alone.
// GD's own background is only hidden, never removed: some layers keep a pointer to it and recolour it.
namespace {
    bool isMenu(CCNode* node) {
        return typeinfo_cast<MenuLayer*>(node) || typeinfo_cast<LevelSelectLayer*>(node) ||
               typeinfo_cast<CreatorLayer*>(node) || typeinfo_cast<LevelSearchLayer*>(node) ||
               typeinfo_cast<LevelBrowserLayer*>(node) || // also map packs, My Levels, Saved and lists of levels
               typeinfo_cast<LevelListLayer*>(node) || typeinfo_cast<LevelInfoLayer*>(node) ||
               typeinfo_cast<EditLevelLayer*>(node) || typeinfo_cast<GJGarageLayer*>(node) ||
               typeinfo_cast<LeaderboardsLayer*>(node) || typeinfo_cast<GauntletSelectLayer*>(node) ||
               typeinfo_cast<GauntletLayer*>(node);
    }

    bool coversScreen(CCNode* node) {
        auto win = CCDirector::get()->getWinSize();
        auto box = node->boundingBox();
        return box.size.width >= win.width * 0.9f && box.size.height >= win.height * 0.9f;
    }

    CCNode* findBackground(CCNode* layer) {
        // the main menu's background is the little game running in it
        if (typeinfo_cast<MenuLayer*>(layer)) return layer->getChildByType<MenuGameLayer>(0);

        if (auto node = layer->getChildByID("background"); node && typeinfo_cast<CCSprite*>(node) && coversScreen(node)) {
            return node;
        }
        for (auto child : CCArrayExt<CCNode*>(layer->getChildren())) {
            if (child->getZOrder() <= 0 && typeinfo_cast<CCSprite*>(child) && coversScreen(child)) return child;
        }
        return nullptr;
    }

    void hide(CCNode* node) {
        if (!node || !node->isVisible()) return;
        node->setUserFlag("gd-bg-hidden"_spr, true);
        node->setVisible(false);
        if (auto game = typeinfo_cast<MenuGameLayer*>(node)) {
            // hidden, but still clickable (a click kills the icon, with its sound): switch that off too
            game->setUserFlag("gd-bg-touch"_spr, game->isTouchEnabled());
            game->setTouchEnabled(false);
        }
    }

    void unhide(CCNode* node) {
        if (!node->getUserFlag("gd-bg-hidden"_spr)) return;
        node->setUserFlag("gd-bg-hidden"_spr, false);
        node->setVisible(true);
        if (auto game = typeinfo_cast<MenuGameLayer*>(node)) {
            game->setTouchEnabled(game->getUserFlag("gd-bg-touch"_spr));
            game->resumeSchedulerAndActions();
        }
    }

    void apply(CCNode* layer, bool on) {
        auto ours = layer->getChildByID("gd-background"_spr);
        if (on && !ours) {
            auto old = findBackground(layer);
            if (!old) return; // not the screen we know: leave it as it is
            auto bg = atlas::ReactiveBackground::create(CCDirector::get()->getWinSize(), true);
            if (!bg) return;
            bg->setID("gd-background"_spr);
            // same z and arrival order as GD's background: drawn exactly where it was, under everything else
            layer->addChild(bg, old->getZOrder());
            bg->setOrderOfArrival(old->getOrderOfArrival());
            hide(old);
            // the ground of the official level pages is part of that scenery
            if (typeinfo_cast<LevelSelectLayer*>(layer)) hide(layer->getChildByType<GJGroundLayer>(0));
            ours = bg;
        } else if (!on && ours) {
            ours->removeFromParentAndCleanup(true);
            for (auto child : CCArrayExt<CCNode*>(layer->getChildren())) unhide(child);
            return;
        }
        // Stop the hidden menu game's cost. Entering the scene resumes it, so this repeats.
        if (on && ours) {
            if (auto game = layer->getChildByType<MenuGameLayer>(0); game && game->getUserFlag("gd-bg-hidden"_spr)) {
                game->pauseSchedulerAndActions();
            }
        }
    }

    void applyScene(CCScene* scene) {
        if (!scene) return;
        if (auto transition = typeinfo_cast<CCTransitionScene*>(scene)) scene = transition->m_pInScene;
        if (!scene || !scene->getChildren()) return;
        bool on = atlas::settings::swapGdBackgrounds();
        for (auto child : CCArrayExt<CCNode*>(scene->getChildren())) {
            if (isMenu(child)) apply(child, on);
        }
    }

    struct Ticker : CCObject {
        void tick(float) {
            applyScene(CCDirector::get()->getRunningScene());
        }
    };

    // Scheduled only while the setting is on: no cost otherwise.
    void setTicking(bool on) {
        static Ticker* ticker = nullptr;
        static bool ticking = false;
        if (on == ticking) return;
        auto scheduler = CCDirector::get()->getScheduler();
        if (!scheduler) return;
        if (!ticker) ticker = new Ticker(); // lives for the mod's lifetime
        if (on) scheduler->scheduleSelector(schedule_selector(Ticker::tick), ticker, 0.f, false);
        else scheduler->unscheduleSelector(schedule_selector(Ticker::tick), ticker);
        ticking = on;
    }
}

namespace atlas::gdbg {
    void refresh() {
        setTicking(settings::swapGdBackgrounds());
    }
}

class $modify(AtlasSceneBackgrounds, AppDelegate) {
    void willSwitchToScene(CCScene* scene) {
        AppDelegate::willSwitchToScene(scene);
        applyScene(scene);
        atlas::gdbg::refresh();
    }
};
