#pragma once

#include "GDServer.hpp"

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

class GJUserScore;

// Glue between local GD data, the cached network sources and the UI.
//   build()   -> instant snapshot from local data + caches (no network)
//   refresh() -> starts background updates; `onChange` runs on the main thread
//                every time a source stored new data (call build() again then).
namespace atlas::profile {
    struct TopCard {
        bool filled = false;
        int levelID = 0;
        std::string name;
        int pcPosition = 0;  // Pointercrate list position, 0 = not on the list
        int gddlTier = 0;    // GDDL tier, 0 = unknown
        int difficulty = 0;  // GJDifficulty value 6..10 (hard demon .. extreme demon), 0 = unknown (another player's card)
        std::string thumbUrl;
    };

    struct Snapshot {
        // Local, always available
        std::string username;
        int accountID = 0;
        bool loggedIn = false;
        int completedDemons = 0;

        // GD servers (cached)
        bool hasStats = false;
        gdserver::UserStats stats;

        // Pointercrate (cached)
        bool pcKnown = false;  // we have a lookup result for this name
        int pcRank = 0;        // current rank, 0 = not ranked
        int pcHighest = 0;     // best rank ever seen (saved locally / hall of fame), 0 = never ranked
        int pcTop100 = 0;      // rank from the cached Pointercrate top-100 name match (1..100), 0 = no match

        std::array<TopCard, 3> top;
    };

    // One completed online demon from the local save.
    struct LocalDemon {
        int levelID = 0;
        std::string name;
        int difficulty = 6; // GJDifficulty value 6..10 (6 = hard demon, 7 easy, 8 medium, 9 insane, 10 extreme)
        int attempts = 0;   // GD's own attempt counter of the level
    };

    // THE hardness ranking (lower = harder; sorts first). Used by the top-3 cards, by hardest::check (HardestCheck) and
    // by goals::evaluate. Group 0 = on the Pointercrate list (by position). Group 1 = everything else: higher EXACT GDDL
    // rating first (when cached), otherwise the int tier, then the in-game difficulty (Easy < Medium < Hard < Insane <
    // Extreme, higher first). `rating` (e.g. 17.43) wins over `gddlTier` (17) when present; 0 / no value = unknown.
    using RankKey = std::tuple<int, double, int>;
    RankKey rankKey(int pcPosition, int gddlTier, std::optional<double> rating, int difficulty);

    // All completed online demons (no network), one entry per level id. Only the Completions tab (and the goal baseline,
    // see Goals.cpp) uses this; everything that asks "has the player beaten it?" uses countedDemons().
    std::vector<LocalDemon> localDemons();

    // localDemons() without the ones switched off on the Completions tab.
    std::vector<LocalDemon> countedDemons();

    // Another player, filled from GD's GJUserScore (the profile popup). Nothing here comes from local save data.
    struct ViewedPlayer {
        std::string username;
        int accountID = 0;
        int userID = 0;
        int iconID = 1;       // displayed icon id (falls back to the cube)
        int iconType = 0;     // IconType value 0..8 (cube .. jetpack)
        int color1 = 0;       // colour indices (GameManager::colorForIdx)
        int color2 = 0;
        int glowColor = 0;
        bool glow = false;
        int stars = 0;
        int demons = 0;
        int moons = 0;
        int globalRank = 0;   // stars leaderboard rank, 0 = unranked / unknown
    };

    // Reads the fields above from a score object (null -> empty player).
    ViewedPlayer viewedFromScore(GJUserScore* score);

    // Same, from a RobTop server user object (getGJUsers20.php / getGJUserInfo20.php, "key:value" pairs parsed into a
    // map). Keys: 1 username, 2 userID, 16 accountID, 9 icon id, 14 icon type, 10 / 11 colours, 51 glow colour
    // (missing -> colour 2), 28 glow enabled (> 0), 3 stars, 4 demons, 52 moons, 30 global rank (else 6). The icon falls
    // back to cube 1 when the id is 0 or the type is not 0..8.
    ViewedPlayer viewedFromServerKeys(std::map<int, std::string> const& kv);

    // Snapshot of a viewed player: only the GD data of that player + the top-100 match. No local data.
    Snapshot buildViewed(ViewedPlayer const& player);

    Snapshot build();

    // A "Top 3 hardest" card for a level id alone (another player's Atlas profile): Pointercrate list entry first
    // (name, position, thumbnail), then the name remembered by `rememberLevelName`, then GD's saved level (only when
    // that level is in this player's own save), plus the cached GDDL tier. Nothing is fetched. Never fails: unknown
    // data stays empty (name "" -> the page shows "Level <id>").
    TopCard cardForLevel(int levelID);

    // Level names found online (GD or GDDL) are remembered by data/LevelNames (GDDL looked up, none: "lvl-name-none2-<id>").
    void rememberLevelName(int levelID, std::string const& name);
    bool levelNameKnown(int levelID); // true when a lookup was already stored (even an empty one)

    void refresh(std::function<void()> onChange);

    // "Hard Demon" ... "Extreme Demon" for a GJDifficulty value 6..10.
    char const* difficultyName(int difficulty);
}
