#pragma once

#include <algorithm>
#include <array>
#include <numeric>
#include <utility>
#include <vector>

// The scoring rule of the skill web. std only, so it can be tested outside the game. Used for the own web
// (skills::compute) and for another player's web built from their hardest levels.
namespace atlas::skills::rule {
    constexpr int kAxes = 8;
    // A level counts for a skill exactly when that skill is one of the level's top 3 GDDL tags by votes (the three
    // icons the GDDL Integration mod shows). A top 3 tag that is not on the web is ignored; no 4th tag replaces it.
    constexpr size_t kTopTags = 3;

    struct Score {
        int hardest = 0; // highest tier among the counted levels = the axis value; 0 = nothing
        int levels = 0;  // counted levels
    };
    using Scores = std::array<Score, kAxes>;

    // Adds one beaten level. `axisTags` = GDDL tag id per axis; `tags` = (tagID, votes), most votes first (ties keep
    // GDDL's order).
    inline void addLevel(Scores& scores, std::array<int, kAxes> const& axisTags, int tier,
                         std::vector<std::pair<int, int>> const& tags) {
        if (tier <= 0) return;
        for (size_t i = 0; i < tags.size() && i < kTopTags; i++) {
            for (int a = 0; a < kAxes; a++) {
                if (tags[i].first != axisTags[a]) continue;
                scores[a].hardest = std::max(scores[a].hardest, tier);
                scores[a].levels++;
            }
        }
    }

    // The skills of ONE level that can affect the web: the axis indexes of its top 3 tags, most votes first. Same rule
    // as addLevel (a tag that is not on the web is skipped, not replaced), so 0 to 3 entries, never one twice.
    inline std::vector<int> webAxes(std::array<int, kAxes> const& axisTags, std::vector<std::pair<int, int>> const& tags) {
        std::vector<int> out;
        for (size_t i = 0; i < tags.size() && i < kTopTags; i++) {
            for (int a = 0; a < kAxes; a++) {
                if (tags[i].first != axisTags[a]) continue;
                if (std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
            }
        }
        return out;
    }

    // Axis indexes, strongest first: higher tier, then more levels, then axis order.
    inline std::array<int, kAxes> strongestFirst(Scores const& scores) {
        std::array<int, kAxes> order;
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            if (scores[a].hardest != scores[b].hardest) return scores[a].hardest > scores[b].hardest;
            return scores[a].levels > scores[b].levels;
        });
        return order;
    }
}
