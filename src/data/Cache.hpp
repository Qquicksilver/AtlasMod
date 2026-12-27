#pragma once

#include <cstdint>
#include <optional>
#include <string>

// Tiny timestamped cache on top of Mod saved values.
// Every network source stores its last good payload here (as JSON text) so the
// UI can show it instantly, and so we never hit a source more than once per
// kRefreshSeconds.
namespace atlas::cache {
    constexpr int64_t kRefreshSeconds = 600; // 10 minutes
    constexpr int64_t kListRefreshSeconds = 3600; // Pointercrate demon list: 1 hour
    constexpr int64_t kTop100RefreshSeconds = 6 * 3600; // Pointercrate top-100 ranking: 6 hours

    int64_t now();

    // Stores a payload and stamps it with the current time.
    void store(std::string const& key, std::string const& payload);

    // Overwrites a payload and marks it as old, so its source is due for a refresh.
    void replace(std::string const& key, std::string const& payload);

    // Returns the last stored payload, if any.
    std::optional<std::string> load(std::string const& key);

    // Seconds since the payload was stored (INT64_MAX when nothing is stored).
    int64_t age(std::string const& key);

    // True when the cached value is older than kRefreshSeconds AND we have not
    // already tried this session within that window (stops hammering on failure).
    bool shouldRefresh(std::string const& key);

    // Same, with an explicit maximum age (the Pointercrate list refreshes once per hour).
    bool shouldRefresh(std::string const& key, int64_t maxAgeSeconds);

    // Call right before starting a request for this key.
    void markAttempt(std::string const& key);
}
