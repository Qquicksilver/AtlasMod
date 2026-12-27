#pragma once

#include <string>
#include <vector>

// Goals tab data: the "Target Level" (saved key names unchanged) and the yearly goals. Everything is stored in Mod saved values
// Saved values: `goals-target-id`, `goals-target-name`, `goals-list` (JSON text).
namespace atlas::goals {
    constexpr int kMaxTier = 39; // GDDL's highest tier (Geode-GDDLIntegration src/Values.h:9)

    enum class Kind { Level = 0, Tier = 1 };

    struct Goal {
        int year = 0;
        Kind kind = Kind::Tier;
        int levelID = 0;               // Kind::Level only
        std::string levelName;         // Kind::Level only
        int targetTier = 0;
        int startHardestTier = 0;      // hardest GDDL tier among all completions when the goal was set
        std::vector<int> baselineIDs;  // completed level ids when the goal was set (only NEW completions count)
        bool completed = false;
        int completedLevelID = 0;
        std::string completedLevelName;
        int completedTier = 0;
        int bestTierThatYear = 0;      // best tier among the new completions noticed during that year
    };

    struct Today {
        int year = 0;
        int month = 1;     // 1..12
        int daysLeft = 0;  // days after today until Dec 31
    };
    Today today(); // local calendar (time + localtime)

    // ---- target level ----
    int targetID(); // 0 = none
    std::string targetName();
    void setTarget(int id, std::string const& name);

    // ---- goals ----
    std::vector<Goal> load();
    void save(std::vector<Goal> const& goals);

    // Creates (or replaces) the goal of `year`. Returns false when that year's goal is already achieved.
    // The baseline is a fresh snapshot of the currently completed levels. A replaced goal keeps its bestTierThatYear.
    bool setGoal(int year, Kind kind, int levelID, std::string const& levelName, int targetTier);

    struct Summary {
        int hardestTier = 0;           // hardest GDDL tier among ALL completions (cached tiers only)
        int hardestID = 0;
        std::string hardestName;
        std::vector<int> pendingIDs;   // new completions (current year goal) whose tier is not known yet
        bool changed = false;          // a goal was completed / updated by this call
    };

    // Re-checks the goals against the player's save and the cached GDDL tiers (no network) and stores changes.
    //  - the current year's goal (if not achieved) completes when a NEW completion is the target level or has tier >= target
    //  - goals of a later year just keep their baseline up to date (they only start counting in their year)
    //  - goals of earlier years are frozen (history)
    Summary evaluate();

    std::string title(Goal const& g);     // "Beat <Level> or harder" / "Beat a Tier N demon"
    std::string subtitle(Goal const& g);  // "Target: GDDL Tier N - any demon at Tier N or above counts"
}
