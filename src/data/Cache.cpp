#include "Cache.hpp"

#include <Geode/Geode.hpp>
#include <ctime>
#include <limits>
#include <unordered_map>

using namespace geode::prelude;

namespace atlas::cache {
    // Attempt times live in memory only (per session).
    static std::unordered_map<std::string, int64_t>& attempts() {
        static std::unordered_map<std::string, int64_t> map;
        return map;
    }

    int64_t now() {
        return static_cast<int64_t>(std::time(nullptr));
    }

    void store(std::string const& key, std::string const& payload) {
        auto mod = Mod::get();
        mod->setSavedValue<std::string>("cache-data/" + key, payload);
        mod->setSavedValue<int64_t>("cache-time/" + key, now());
    }

    void replace(std::string const& key, std::string const& payload) {
        auto mod = Mod::get();
        mod->setSavedValue<std::string>("cache-data/" + key, payload);
        mod->setSavedValue<int64_t>("cache-time/" + key, 0);
    }

    std::optional<std::string> load(std::string const& key) {
        auto mod = Mod::get();
        if (!mod->hasSavedValue("cache-data/" + key)) return std::nullopt;
        return mod->getSavedValue<std::string>("cache-data/" + key);
    }

    int64_t age(std::string const& key) {
        auto mod = Mod::get();
        if (!mod->hasSavedValue("cache-time/" + key)) {
            return std::numeric_limits<int64_t>::max();
        }
        return now() - mod->getSavedValue<int64_t>("cache-time/" + key);
    }

    bool shouldRefresh(std::string const& key, int64_t maxAgeSeconds) {
        if (age(key) < maxAgeSeconds) return false;
        auto it = attempts().find(key);
        if (it != attempts().end() && now() - it->second < maxAgeSeconds) return false;
        return true;
    }

    bool shouldRefresh(std::string const& key) {
        return shouldRefresh(key, kRefreshSeconds);
    }

    void markAttempt(std::string const& key) {
        attempts()[key] = now();
    }
}
