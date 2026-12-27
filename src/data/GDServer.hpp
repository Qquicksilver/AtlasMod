#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

// RobTop's servers: getGJUserInfo20.php.
//
// What we can get per player:   stars, demons, moons (counts) and key 30
//                               ("globalRank", the STARS leaderboard rank).
// What we can NOT get per player: a Demons rank or a Moons rank. The user
//                               object has no key for them. Only the top-N
//                               leaderboards could reveal them and that needs
//                               extra auth, so the Atlas comparison only ever
//                               ranks the Stars category.
namespace atlas::gdserver {
    struct UserStats {
        int stars = 0;
        int demons = 0;
        int moons = 0;
        int globalRank = 0; // 0 = unranked / unknown
    };

    // Last good response from the cache, if any.
    std::optional<UserStats> cached(int accountID);
    bool needsRefresh(int accountID);

    // Async fetch. `done(true)` is called on the main thread after the cache was
    // updated; `done(false)` on any failure. Never throws.
    void fetch(int accountID, std::function<void(bool)> done);

    // The player's own GD friends (getGJUserList20.php, type 0): account ids, at most 1000. Cached for one hour under
    // "gd-friends-<accountID>". `cachedFriends` returns the stored list even when stale (`fresh` = younger than 1 h).
    // `fetchFriends` (main thread callback): nullopt = failed (no login / gjp2 / network / unreadable answer); an empty
    // vector = no friends. Uses the logged-in account's gjp2 only for this one request to boomlings.com.
    std::optional<std::vector<int>> cachedFriends(int accountID, bool* fresh = nullptr);
    void fetchFriends(int accountID, std::function<void(std::optional<std::vector<int>>)> cb);
}
