#pragma once

#include <Geode/Geode.hpp>
#include <functional>

// Opening / playing a level by its online ID from the Advisor cards.
namespace atlas::levels {
    // The level GD already has saved WITH its level data (non-empty m_levelString), or nullptr.
    GJGameLevel* savedWithData(int id);

    // PlayLayer::scene(level, false) with a fade, same as LevelInfoLayer::onPlay (replaceScene).
    void play(GJGameLevel* level);

    // LevelInfoLayer::scene(level, false) pushed with a fade.
    void openInfo(GJGameLevel* level);

    // Fallback: GD's search scene for the id (same as typing it into the search box).
    void openBrowserSearch(int id);

    // Downloads the level with GameLevelManager::downloadLevel and a LevelDownloadDelegate.
    // `cb` runs on the main thread (one frame later) with the downloaded level, or nullptr on failure.
    // Starting a new download detaches the callback of a previous, still pending one.
    void download(int id, std::function<void(GJGameLevel*)> cb);
}
