#pragma once

#include "ProfileService.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

// RobTop's user search: POST getGJUsers20.php (form: str=<name>, page=0, secret). Used by the List tab's Player List to
// turn a Pointercrate name into a GD account (account id + icon + stats).
//
//   - Exact match only: the user whose key 1 (username) equals the searched name, ASCII case-insensitive. No match =
//     NotFound (we never guess), also a match without an account id (no profile popup possible).
//   - Cached persistently (Cache module) under "gd-user-<lowercased name>": found results for 7 days, NotFound for 1 day.
//     Failed (network / garbage answer) is never cached.
//   - All requests go through ONE queue here: at most one is on the wire, the next one starts kRequestGapMs after the
//     previous answer (Player List, Players tab and searches share it).
namespace atlas::gdusers {
    enum class Status { Found, NotFound, Failed };

    struct Result {
        Status status = Status::Failed;
        profile::ViewedPlayer player; // valid when status == Found
    };

    constexpr int64_t kFoundTtlSeconds = 7 * 24 * 3600;
    constexpr int64_t kNotFoundTtlSeconds = 24 * 3600;
    constexpr int kRequestGapMs = 250; // minimum gap between two requests

    // A "name" of the form "#<account id>" (players from the known-accounts table) asks getGJUserInfo20.php for that
    // account instead, in the same queue and cache.

    // Cache key of a (clan-tag free) name: "gd-user-" + ASCII-lowercased name.
    std::string cacheKey(std::string const& name);

    // Fresh cache entry (Found or NotFound) or nullopt (never looked up, expired, unreadable). No network.
    std::optional<Result> cached(std::string const& name);

    // Cached result -> `cb` is called right away (synchronously) with it. Otherwise one queued POST; `cb` runs on the
    // main thread with Found / NotFound (stored in the cache) or Failed (not stored). `priority` = the player asked for
    // this one (search field): it goes to the front of the queue. Main thread only. Never throws.
    void lookup(std::string const& name, std::function<void(Result)> cb, bool priority = false);
}
