#pragma once

#include <functional>

class GJGameLevel;

// "Possible hardest": would beating this demon make it the player's new hardest? Informative only.
// Uses EXACTLY the ranking of the profile's top 3 (profile::rankKey, ProfileService.hpp): Pointercrate position first,
// then the exact GDDL rating (int tier when no exact rating is cached; int tiers on both sides when only one has an
// exact rating), then the in-game difficulty. Cache-only, no
// network, cheap enough for every LevelCell (the player's current hardest is recomputed at most once per second).
namespace atlas::hardest {
    enum class Verdict { PossibleHardest, NotHarder, Beaten, Unknown };

    // gdDifficulty: GJDifficulty demon value 6..10 (6 hard, 7 easy, 8 medium, 9 insane, 10 extreme); 0 = not a demon / unknown.
    // Rules, in order: completed (and not switched off on the Completions tab) -> Beaten; not a demon -> Unknown; no completed demons -> PossibleHardest; level has no
    // Pointercrate position and no cached GDDL tier while the current hardest has one -> Unknown; otherwise the keys are
    // compared (strictly better than the current hardest -> PossibleHardest, else NotHarder).
    Verdict check(int levelID, int gdDifficulty);

    // Same for a GD level object (null / editor / non-demon levels -> Unknown). Demon difficulty mapping as in
    // profile::localDemons: m_demonDifficulty 0 -> 6, otherwise +4.
    Verdict checkLevel(GJGameLevel* level);

    // GJDifficulty demon value (6..10) of a level, 0 when it is not an online demon.
    int demonDifficultyOf(GJGameLevel* level);

    // Looks up the GDDL tier + exact rating of ONE level when the cache lacks them (tier unknown, or tier cached
    // without a rating) and stores them. `done` runs on the main thread after a stored result, and only then. At most
    // one attempt per level per session. Only used by the level info screen.
    void fetchTierIfMissing(int levelID, std::function<void()> done);

    // Forget the cached snapshot of the current hardest (called after new data was stored).
    void invalidate();
}
