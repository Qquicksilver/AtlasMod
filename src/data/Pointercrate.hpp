#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// Pointercrate (https://pointercrate.com).
//   Player rank : GET /api/v1/players/ranking/?name_contains=<name>&limit=100
//                 -> [{id, name, rank, score, nationality, ...}], we keep the exact name.
//   Demon list  : GET /api/v2/demons/listed/?limit=100[&after=<position>]
//                 -> [{id, position, name, requirement, video, thumbnail, publisher{id,name,banned},
//                      verifier{id,name,banned}, level_id}]
namespace atlas::pointercrate {
    enum class Tier { None, Bronze, Silver, Gold, Diamond, Chromatic };

    // 0 (or anything > 100) -> None, 1 -> Chromatic, <=3 Diamond, <=10 Gold, <=25 Silver, <=100 Bronze
    Tier tierForRank(int rank);
    char const* tierName(Tier tier);

    // Hardcoded best-ever ranks for known players (name -> best rank).
    // Intentionally EMPTY for now: it is meant to be filled in later with
    // players who used to be on the list but can no longer be looked up.
    int hallOfFameRank(std::string const& name);

    // One listed demon (GET /api/v2/demons/listed/).
    struct ListedDemon {
        int id = 0;          // pointercrate's own demon id
        int levelID = 0;     // GD level id, 0 = pointercrate has none
        int position = 0;
        int requirement = 0; // minimum record percentage ("List%")
        std::string name;
        std::string publisher;
        std::string verifier;
        std::string video;     // may be empty
        std::string thumbnail; // full URL (usually a YouTube thumbnail)
    };

    // Position ranges of the three list tabs.
    constexpr int kMainEnd = 75;      // Main list: 1-75
    constexpr int kExtendedEnd = 150; // Extended: 76-150, Legacy: 151+

    // Levels that were ever #1 on the list (GD level ids). INTENTIONALLY EMPTY: the user will provide the list.
    // A level in this set shows "Initially placed at #1" on its row in the List tab.
    bool isFormerNumberOne(int levelID);

    struct RankResult {
        int rank = 0; // 0 = not on the ranking
    };

    // Rank lookup (cache + network).
    std::optional<RankResult> cachedRank(std::string const& name);
    bool rankNeedsRefresh(std::string const& name);
    void fetchRank(std::string const& name, std::function<void(bool)> done);

    // ---- top 100 ranking ---------------------------------------------------
    // GET /api/v1/players/ranking/?limit=100 -> bare array of {rank, id, name, score, banned, nationality}.
    // Cached under "pc-top100" (refreshed when older than ~6 hours, the cache is kept when a refresh fails).
    struct RankedPlayer {
        int rank = 0;
        int id = 0;
        std::string name;
        double score = 0.0;
        bool banned = false;
        std::string nationality; // country name or ""
    };
    std::vector<RankedPlayer> const& top100();     // parsed cache (empty = never fetched)
    bool top100NeedsRefresh();                      // older than 6 h and not attempted within 6 h
    void fetchTop100(std::function<void(bool)> done); // coalesced; done(true) = new data stored (main thread)
    bool top100Fetching();                          // a request is in flight (a new caller joins it via fetchTop100)
    int64_t top100Age();                            // seconds since the cache was stored, INT64_MAX = never

    // "[Clan] Name" -> "Name": strips ONE leading "[...]" tag and the spaces after it, then trims.
    std::string stripClanTag(std::string const& pointercrateName);
    // Rank (1..100) of a GD account in the top 100, 0 = none / list not loaded. An account in the known-accounts table
    // (data/KnownAccounts.hpp) is found by its Pointercrate id, whatever its GD name is. Everyone else is matched by the
    // stripped name (ASCII case-insensitive, best rank when several match), never against an entry that is in the table.
    int top100Rank(std::string const& gdUsername, int accountID);

    // True when the table says a top-100 player of this name is another GD account.
    bool nameBelongsToOther(std::string const& gdUsername, int accountID);

    // ---- demon list --------------------------------------------------------
    // Two cached parts with their own timestamps:
    //   part 1 "Main + Extended": pages of 100 from the start until position >= 150 (so positions 1-200 in
    //          practice) or a short page,
    //   part 2 "Legacy": positions 151+ (pages after=150), only fetched when the Legacy tab is opened.
    // demons() is the merged view (sorted by position, includes demons without a level id).
    // Requests are coalesced: fetching while a request of the same part is in flight only adds a callback.
    // Callbacks run on the main thread with true = the part was refreshed.
    std::vector<ListedDemon> const& demons();
    std::unordered_map<int, ListedDemon> cachedList(); // keyed by GD level id (demons without one are skipped)

    int64_t listAge();   // seconds since part 1 was stored, INT64_MAX = never
    int64_t legacyAge(); // same for part 2
    bool legacyLoaded();

    bool listNeedsRefresh();   // older than 1 hour and not attempted within the last hour
    bool legacyNeedsRefresh();
    bool listFetching();
    bool legacyFetching();
    bool listFailed();   // the last attempt of this session failed
    bool legacyFailed();
    void fetchList(std::function<void(bool)> done);
    void fetchLegacy(std::function<void(bool)> done);

    // ---- first seen (groundwork, not displayed yet) -------------------------
    // Position of a demon (pointercrate id) the first time Atlas saw it, and the UTC date (YYYY-MM-DD).
    struct FirstSeen {
        int position = 0;
        std::string date;
    };
    std::optional<FirstSeen> firstSeen(int pointercrateID);
}
