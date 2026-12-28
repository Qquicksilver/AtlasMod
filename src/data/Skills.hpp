#pragma once

#include "SkillRule.hpp"

#include <array>
#include <functional>
#include <string>
#include <vector>

// Skill web + recommendations for the Advisor tab.
//   compute()               -> instant skill web from the caches (no network)
//   scan()                  -> background lookups of tier + tags for the player's completed demons
//   fetchRecommendations()  -> GDDL search per strong / weak skill, merged
//
namespace atlas::skills {
    constexpr int kAxisCount = 8;
    constexpr int kTabCount = 5;
    constexpr int kUnlockDemons = 1;     // GDDL-rated demons needed for the web
    constexpr float kTierMax = 40.f;     // scale of the published skill values (0..100); drawing is relative

    struct AxisDef {
        char const* name;
        int tagID;
    };
    // Clockwise from the top.
    inline constexpr std::array<AxisDef, kAxisCount> kAxes = {{
        {"Wave", 5}, {"Ship", 2}, {"Timings", 14}, {"Memory", 9},
        {"Nerve Control", 8}, {"High CPS", 13}, {"Flow", 15}, {"Duals", 11},
    }};

    // Difficulty tabs (the GDDL `difficulty` query value is the same word).
    inline constexpr std::array<char const*, kTabCount> kTabNames = {"Easy", "Medium", "Hard", "Insane", "Extreme"};

    // GJDifficulty demon value (6 hard, 7 easy, 8 medium, 9 insane, 10 extreme) -> tab index 0..4.
    int tabForDifficulty(int gdDifficulty);

    // GDDL tag name for a tag id (1..20), "" when unknown.
    char const* tagName(int tagID);

    struct Axis {
        float value = 0.f;   // hardest counted tier (same as `hardest`); 0 = nothing
        int levels = 0;      // counted levels
        int hardest = 0;     // hardest counted tier
        bool strong = false;
        bool weak = false;
    };

    struct Web {
        std::array<Axis, kAxisCount> axes;
        int ratedDemons = 0;        // completed demons that have a GDDL tier
        int hardestTier = 0;
        int hardestDifficulty = 10; // GJDifficulty value of the hardest demon (10 when unknown)
        bool unlocked = false;      // ratedDemons >= kUnlockDemons
        bool readFailed = false;    // locked because GDDL lookups failed, not (as far as known) for lack of demons
        std::array<int, 3> best = {0, 1, 2}; // axis indexes, strongest first (valid when unlocked)
        std::array<int, 3> weak = {5, 6, 7}; // axis indexes, weakest first (valid when unlocked)
    };

    // Shown instead of kLockedText when readFailed.
    inline constexpr char const* kReadFailedText = "Couldn't read tiers from GDDL - try again later";
    inline constexpr char const* kLockedText = "Beat a GDDL-rated demon to unlock";

    // GDDL tag id per axis, in axis order (for rule::addLevel).
    std::array<int, kAxisCount> axisTags();

    Web compute();

    // ---- background scan ---------------------------------------------------------
    // Looks up tier + tags for completed demons, hardest in-game difficulty first, one request at a time,
    // at most 60 new levels per session (failed lookups do not count; a later call tries them again). `onChange` runs
    // on the main thread after every stored result and when the scan ends (it replaces the previous listener).
    // Does nothing when there is nothing to look up.
    void scan(std::function<void()> onChange);
    bool scanning();

    // ---- recommendations ---------------------------------------------------------
    enum class Kind { Comfort, Weakness };

    struct Rec {
        int levelID = 0;
        std::string name;
        int tier = 0;
        double rating = 0.0; // exact GDDL rating, 0 = unknown (search cache written before v1.0.0)
        int searchTag = 0; // the skill whose search returned it
        int tag1 = 0;      // top two GDDL tags of the level (0 = unknown)
        int tag2 = 0;
    };

    // tab = 0..4 (kTabNames). `cb(recs)` runs on the main thread (empty on failure). One chain per call.
    void fetchRecommendations(Kind kind, int tab, Web const& web, std::function<void(std::vector<Rec>)> cb);
}
