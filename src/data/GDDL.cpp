#include "GDDL.hpp"
#include "Cache.hpp"
#include "GDDLParse.hpp"
#include "Http.hpp"
#include "Text.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::gddl {
    static constexpr char const* kKey = "gddl-tiers";
    static constexpr char const* kLevelUrl = "https://gdladder.com/api/levels/";
    static constexpr char const* kSearchUrl = "https://gdladder.com/api/levels";

    // ---- one-time clean-up (v1.0.1) ------------------------------------------------
    // Earlier versions could not read API v4 and cached every level as "no tier" (and could cache empty tag lists).
    // Those entries are dropped once; rated tiers and real tag lists stay. Called before ANY read of either cache.
    static void migrateCaches() {
        static bool checked = false;
        if (checked) return;
        checked = true;
        constexpr char const* kVersionKey = "gddl-cache-version";
        auto mod = Mod::get();
        if (mod->getSavedValue<int64_t>(kVersionKey, 0) >= 2) return;

        auto clean = [](char const* key, auto keep) {
            auto raw = cache::load(key);
            if (!raw) return;
            auto json = matjson::parse(*raw);
            cache::replace(key, keep(json.isOk() ? json.unwrap() : matjson::Value::object()).dump(0));
        };
        clean(kKey, parse::keepRatedTiers);
        clean("gddl-tags", parse::keepTagged);
        mod->setSavedValue<int64_t>(kVersionKey, 2);
    }

    // Level ids whose last tier / tags request failed this session.
    static std::unordered_set<int>& failedTiers() {
        static std::unordered_set<int> ids;
        return ids;
    }

    static std::unordered_set<int>& failedTags() {
        static std::unordered_set<int> ids;
        return ids;
    }

    bool tierFailed(int id) {
        return failedTiers().contains(id);
    }

    bool tagsFailed(int id) {
        return failedTags().contains(id);
    }

    std::unordered_map<int, int> cachedTiers() {
        migrateCaches();
        std::unordered_map<int, int> out;
        auto raw = cache::load(kKey);
        if (!raw) return out;
        auto json = matjson::parse(*raw);
        if (json.isErr() || !json.unwrap().isObject()) return out;
        // Object entries iterate as values that remember their key.
        for (auto const& value : json.unwrap()) {
            auto key = value.getKey();
            if (!key) continue;
            out[std::atoi(key->c_str())] = static_cast<int>(value.asInt().unwrapOr(0));
        }
        return out;
    }

    static void saveTiers(std::unordered_map<int, int> const& tiers) {
        auto json = matjson::Value::object();
        for (auto const& [id, tier] : tiers) {
            json[std::to_string(id)] = tier;
        }
        cache::store(kKey, json.dump(0));
    }

    // ---- exact ratings (v0.12.0) ---------------------------------------------------
    // Parallel cache "gddl-ratings": {"<level id>": 17.43, ...}, 2 decimals. The int cache above is untouched.
    static constexpr char const* kRatingsKey = "gddl-ratings";

    std::unordered_map<int, double> cachedRatings() {
        std::unordered_map<int, double> out;
        auto raw = cache::load(kRatingsKey);
        if (!raw) return out;
        auto json = matjson::parse(*raw);
        if (json.isErr() || !json.unwrap().isObject()) return out;
        for (auto const& value : json.unwrap()) {
            auto key = value.getKey();
            if (!key || !value.isNumber()) continue;
            out[std::atoi(key->c_str())] = value.asDouble().unwrapOr(0.0);
        }
        return out;
    }

    std::optional<double> ratingFor(int id) {
        auto all = cachedRatings();
        auto it = all.find(id);
        if (it == all.end()) return std::nullopt;
        return it->second;
    }

    static void saveRatings(std::unordered_map<int, double> const& ratings) {
        auto json = matjson::Value::object();
        for (auto const& [id, r] : ratings) {
            json[std::to_string(id)] = std::round(r * 100.0) / 100.0;
        }
        cache::store(kRatingsKey, json.dump(0));
    }

    static void storeRating(int id, double rating) {
        if (id <= 0 || rating <= 0.0) return;
        auto all = cachedRatings();
        all[id] = rating;
        saveRatings(all);
    }

    void storeTier(int id, int tier, std::optional<double> rating) {
        if (id <= 0 || tier <= 0) return;
        auto tiers = cachedTiers();
        tiers[id] = tier;
        saveTiers(tiers);
        if (rating && *rating > 0.0) storeRating(id, *rating);
    }

    // A level needs a lookup when its tier is unknown, or the tier is known (> 0) but the exact rating is not.
    static bool isMissing(int id, std::unordered_map<int, int> const& tiers, std::unordered_map<int, double> const& ratings) {
        auto it = tiers.find(id);
        if (it == tiers.end()) return true;
        return it->second > 0 && !ratings.contains(id);
    }

    bool needsFetch(int id) {
        return isMissing(id, cachedTiers(), cachedRatings());
    }

    bool needsRefresh(std::vector<int> const& ids) {
        if (!cache::shouldRefresh(kKey)) return false;
        auto known = cachedTiers();
        auto ratings = cachedRatings();
        for (int id : ids) {
            if (isMissing(id, known, ratings)) return true;
        }
        return false;
    }

    void fetchTier(int id, std::function<void(bool ok)> done) {
        http::Request req;
        req.url = kLevelUrl + std::to_string(id);
        req.userAgent = "Atlas-GeodeMod";
        req.expectJson = true;
        req.timeoutSecs = 15;

        http::send(std::move(req), [id, done = std::move(done)](web::WebResponse res) mutable {
            auto fail = [&] {
                failedTiers().insert(id);
                done(false); // nothing is cached: asked again later
            };
            // 404 = level unknown to GDDL: remember it as "no tier" so we do not retry.
            bool notFound = res.code() == 404;
            if (!res.ok() && !notFound) return fail();

            int tier = 0;
            double exact = 0.0;
            if (res.ok()) {
                auto json = res.json();
                if (json.isErr()) return fail();
                auto level = parse::level(json.unwrap());
                if (level.status == parse::Level::Status::Unknown) {
                    geode::log::warn("Atlas: unrecognised GDDL level response for {}", id);
                    return fail();
                }
                if (level.status == parse::Level::Status::Rated) {
                    exact = level.rating;
                    tier = static_cast<int>(std::lround(exact));
                }
            }

            failedTiers().erase(id);
            auto tiers = cachedTiers();
            tiers[id] = tier > 0 ? tier : 0;
            saveTiers(tiers);
            if (tier > 0) storeRating(id, exact);
            done(true);
        });
    }

    // ---- tags ----------------------------------------------------------------------
    static constexpr char const* kTagsKey = "gddl-tags";

    static std::unordered_map<int, TagList>& tagMap() {
        static std::unordered_map<int, TagList> map;
        static bool loaded = false;
        if (loaded) return map;
        loaded = true;
        migrateCaches();
        auto raw = cache::load(kTagsKey);
        if (!raw) return map;
        auto json = matjson::parse(*raw);
        if (json.isErr() || !json.unwrap().isObject()) return map;
        // {"<level id>": [[tagID, count], ...]}
        for (auto const& value : json.unwrap()) {
            auto key = value.getKey();
            if (!key || !value.isArray()) continue;
            TagList list;
            for (auto const& pair : value) {
                list.emplace_back(
                    static_cast<int>(pair[size_t(0)].asInt().unwrapOr(0)),
                    static_cast<int>(pair[size_t(1)].asInt().unwrapOr(0))
                );
            }
            map[std::atoi(key->c_str())] = std::move(list);
        }
        return map;
    }

    std::unordered_map<int, TagList> const& cachedTags() {
        return tagMap();
    }

    static void storeTags(int id, TagList list) {
        auto& map = tagMap();
        map[id] = std::move(list);
        auto json = matjson::Value::object();
        for (auto const& [levelID, tags] : map) {
            auto arr = matjson::Value::array();
            for (auto const& [tag, count] : tags) {
                auto pair = matjson::Value::array();
                pair.push(tag);
                pair.push(count);
                arr.push(pair);
            }
            json[std::to_string(levelID)] = arr;
        }
        cache::store(kTagsKey, json.dump(0));
    }

    void fetchTags(int id, std::function<void(bool ok)> done) {
        http::Request req;
        req.url = kLevelUrl + std::to_string(id) + "/tags";
        req.userAgent = "Atlas-GeodeMod";
        req.expectJson = true;
        req.timeoutSecs = 15;

        http::send(std::move(req), [id, done = std::move(done)](web::WebResponse res) mutable {
            auto fail = [&] {
                failedTags().insert(id);
                done(false);
            };
            bool notFound = res.code() == 404;
            if (!res.ok() && !notFound) return fail();

            TagList list;
            if (res.ok()) {
                auto json = res.json();
                if (json.isErr()) return fail();
                auto parsed = parse::tags(json.unwrap());
                if (!parsed) {
                    geode::log::warn("Atlas: unrecognised GDDL tags response for {}", id);
                    return fail();
                }
                list = std::move(*parsed);
            }
            failedTags().erase(id);
            storeTags(id, std::move(list));
            done(true);
        });
    }

    // ---- search --------------------------------------------------------------------
    void searchLevels(SearchParams p, std::function<void(bool, std::vector<SearchHit>)> cb) {
        http::Request req;
        req.url = kSearchUrl;
        req.userAgent = "Atlas-GeodeMod";
        req.expectJson = true;
        req.timeoutSecs = 20;
        // Parameter names/values from the GDDL Integration mod (SearchObject.h/.cpp). Defaults are omitted there.
        req.params.emplace_back("page", std::to_string(p.page));
        req.params.emplace_back("limit", std::to_string(std::min(25, std::max(1, p.limit))));
        if (p.minRating > 0) req.params.emplace_back("minRating", std::to_string(p.minRating));
        if (p.maxRating > 0) req.params.emplace_back("maxRating", std::to_string(p.maxRating));
        if (p.topTagID > 0) req.params.emplace_back("topTagID", std::to_string(p.topTagID));
        if (!p.difficulty.empty()) {
            // API v4 rejects "Extreme": values are lowercase (the capitalised ones are only our display names).
            std::string difficulty = p.difficulty;
            for (auto& ch : difficulty) {
                if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            }
            req.params.emplace_back("difficulty", std::move(difficulty));
        }
        if (!p.name.empty()) req.params.emplace_back("name", p.name);
        if (p.minID > 0) req.params.emplace_back("minID", std::to_string(p.minID));
        if (p.maxID > 0) req.params.emplace_back("maxID", std::to_string(p.maxID));
        req.params.emplace_back("sort", p.sort);
        req.params.emplace_back("sortDirection", p.sortDirection);

        http::send(std::move(req), [cb = std::move(cb)](web::WebResponse res) mutable {
            std::vector<SearchHit> hits;
            if (!res.ok()) return cb(false, std::move(hits));
            auto json = res.json();
            if (json.isErr()) return cb(false, std::move(hits));
            auto parsed = parse::search(json.unwrap());
            if (!parsed) {
                geode::log::warn("Atlas: unrecognised GDDL search response");
                return cb(false, std::move(hits));
            }
            for (auto& entry : *parsed) {
                SearchHit hit;
                hit.id = entry.id;
                hit.rating = entry.rating;
                hit.tier = static_cast<int>(std::lround(entry.rating));
                hit.name = text::sanitize(entry.name, false); // printable ASCII only before it reaches a label
                hits.push_back(std::move(hit));
            }
            cb(true, std::move(hits));
        });
    }

    namespace {
        struct Job {
            std::vector<int> queue;
            size_t index = 0;
            int failures = 0; // in a row
            std::function<void()> progress;
            std::function<void()> done;
        };

        // One request at a time: the next one is only sent from the previous one's main-thread callback.
        void next(std::shared_ptr<Job> job) {
            if (job->index >= job->queue.size()) return job->done();
            int id = job->queue[job->index];
            fetchTier(id, [job](bool ok) {
                if (ok) {
                    job->failures = 0;
                    if (job->progress) job->progress();
                } else if (++job->failures >= kMaxConsecutiveFailures) {
                    return job->done(); // GDDL looks unreachable: stop quietly
                }
                job->index++; // one bad level does not block the others
                next(job);
            });
        }
    }

    void fetchMissing(std::vector<int> ids, std::function<void()> progress, std::function<void()> done) {
        cache::markAttempt(kKey);
        auto known = cachedTiers();
        auto job = std::make_shared<Job>();
        auto ratings = cachedRatings();
        for (int id : ids) {
            if (isMissing(id, known, ratings)) job->queue.push_back(id);
        }
        // Levels that already failed go last, so they cannot keep the others waiting.
        std::stable_partition(job->queue.begin(), job->queue.end(), [](int id) { return !tierFailed(id); });
        job->progress = std::move(progress);
        job->done = std::move(done);
        next(job);
    }
}
