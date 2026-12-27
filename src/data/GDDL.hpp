#pragma once

#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Geometry Dash Demon Ladder (https://gdladder.com), API v4. The older formats are still parsed (GDDLParse.hpp).
//   Level tier: GET /api/levels/<gd level id>
//               -> {id: "<uuid>", levelId, mode, rating, defaultRating, ratingCount, ..., Meta: {name, ...}}
//                  rating / defaultRating may be null (both null = no tier)
//   Level tags: GET /api/levels/<gd level id>/tags -> [{tagId, ReactCount, HasVoted}]   (Advisor tab; reactCount accepted too)
//   Search:     GET /api/levels?page&limit&minRating&maxRating&topTagID&difficulty&sort&sortDirection
//               -> {total, limit, page, data: [{id: "<uuid>", levelId, mode, rating, name, difficulty, ...}]}
//                  difficulty values are lowercase
//   A response in a shape we do not recognise is a failed lookup: it is never cached.
//   There is NO confirmed player/stats lookup in the public API we could verify,
//   so no GDDL player stats are shown.
namespace atlas::gddl {
    constexpr int kMaxConsecutiveFailures = 3; // lookups stop after this many failed levels in a row

    // True when the last tier / tags request for this level failed this session.
    bool tierFailed(int id);
    bool tagsFailed(int id);

    // level id -> tier (1..39). 0 means "looked up, GDDL has no tier".
    std::unordered_map<int, int> cachedTiers();

    // True when the batch is due (<=10 min rule) and some of `ids` are unknown.
    bool needsRefresh(std::vector<int> const& ids);

    // Looks up the ids that are missing from the cache, one request at a time
    // (polite to the API), saving after every response. `progress(true)` is called
    // after each stored result; a failed level is skipped; `done()` when finished or after
    // kMaxConsecutiveFailures failures in a row.
    void fetchMissing(std::vector<int> ids, std::function<void()> progress, std::function<void()> done);

    // Looks up ONE level's tier and stores it (0 = GDDL has no tier). `done(false)` on network trouble or an
    // unrecognised response (nothing is stored then).
    void fetchTier(int id, std::function<void(bool ok)> done);

    // Exact (float) ratings, level id -> rating with 2 decimals (cache key "gddl-ratings", parallel to "gddl-tiers",
    // which keeps the rounded int). Filled wherever a tier is stored. Missing = never seen with a rating.
    std::unordered_map<int, double> cachedRatings();
    std::optional<double> ratingFor(int id);

    // True when the level has no cached tier, or a tier > 0 but no exact rating (tier 0 = "no tier" never has one).
    bool needsFetch(int id);

    // Stores a tier that is already known (e.g. from a search hit) in the same cache, plus its exact rating when
    // given. tier <= 0 is ignored.
    void storeTier(int id, int tier, std::optional<double> rating = std::nullopt);

    // ---- skillset tags (Advisor) ----
    // (tagID, reactCount) pairs sorted by reactCount descending (stable). Empty = level has no tags.
    using TagList = std::vector<std::pair<int, int>>;

    // level id -> tags, cached forever. Loaded from the Mod saved values once, then kept in memory.
    std::unordered_map<int, TagList> const& cachedTags();

    // Looks up ONE level's tags and stores them (404 = remembered as "no tags"). `done(false)` on network trouble
    // or an unrecognised response.
    void fetchTags(int id, std::function<void(bool ok)> done);

    // ---- search (Advisor recommendations) ----
    struct SearchParams {
        int topTagID = 0;            // 0 = any
        std::string difficulty;      // "Easy" | "Medium" | "Hard" | "Insane" | "Extreme", empty = any
        int minRating = 0;           // 0 = not sent
        int maxRating = 0;           // 0 = not sent
        int page = 0;
        int limit = 25;              // the API maximum
        // Goals tab (level picker). Empty / 0 = not sent.
        std::string name;            // `name=` (the GDDL mod limits it to 22 characters)
        int minID = 0;               // `minID=` / `maxID=` (same value twice = one specific level)
        int maxID = 0;
        std::string sort = "ratingCount";     // "rating" | "ratingCount" | ... (SearchObject.h:18-24)
        std::string sortDirection = "desc";   // "asc" | "desc"
    };

    struct SearchHit {
        int id = 0;
        std::string name;            // may be empty when the response has no name field we recognise
        int tier = 0;                // round(rating), 0 = unknown
        double rating = 0.0;         // exact rating, 0 = unknown
    };

    // Sorted by rating count, most-voted first. `cb(ok, hits)` runs on the main thread.
    void searchLevels(SearchParams params, std::function<void(bool ok, std::vector<SearchHit> hits)> cb);
}
