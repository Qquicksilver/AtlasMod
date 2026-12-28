#include "Skills.hpp"
#include "AtlasServer.hpp"
#include "Cache.hpp"
#include "GDDL.hpp"
#include "HardestCheck.hpp"
#include "ProfileService.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <memory>
#include <numeric>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::skills {
    namespace {
        constexpr int kMaxNewLookups = 60;          // new levels per session
        constexpr int64_t kSearchCacheSeconds = 24 * 60 * 60;
        constexpr float kShareThreshold = 0.20f;    // a tag counts when it has >= 20% of the level's votes ...
        constexpr size_t kTopTagsAlwaysCount = 2;   // ... or is one of the level's top 2 tags

        // GDDL tag names, index = tag id (same table as the GDDL Integration mod's Skillsets::skillsetNames).
        constexpr char const* kTagNames[] = {
            "", "Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Nerve Control", "Memory", "Learny",
            "Duals", "Chokepoints", "High CPS", "Timings", "Flow", "Overall", "Gimmicky", "Fast-Paced",
            "Slow-Paced", "Swing",
        };

        std::function<void()>& listener() {
            static std::function<void()> fn;
            return fn;
        }

        void notify() {
            if (listener()) listener()();
        }

        bool& running() {
            static bool value = false;
            return value;
        }

        int& usedLookups() {
            static int value = 0;
            return value;
        }
    }

    int tabForDifficulty(int gdDifficulty) {
        switch (gdDifficulty) {
            case 7: return 0;  // easy
            case 8: return 1;  // medium
            case 6: return 2;  // hard
            case 9: return 3;  // insane
            default: return 4; // extreme
        }
    }

    char const* tagName(int tagID) {
        if (tagID < 1 || tagID >= static_cast<int>(std::size(kTagNames))) return "";
        return kTagNames[tagID];
    }

    std::string unlockText(int ratedDemons) {
        if (ratedDemons <= 0) return fmt::format("Beat {} GDDL-rated demons to unlock", kUnlockDemons);
        return fmt::format("{} of {} GDDL-rated demons beaten - {} more to unlock", ratedDemons, kUnlockDemons,
                           std::max(0, kUnlockDemons - ratedDemons));
    }

    // ---- skill web ------------------------------------------------------------------
    Web compute() {
        Web web;
        auto demons = profile::localDemons();
        auto tiers = gddl::cachedTiers();
        auto const& tags = gddl::cachedTags();

        std::array<std::vector<int>, kAxisCount> axisTiers;
        int hardestRank = -1;
        bool haveRatedHardest = false;
        int unread = 0;          // completed demons GDDL has not answered for
        bool lookupFailed = false;

        for (auto const& d : demons) {
            int tier = 0;
            if (auto it = tiers.find(d.levelID); it != tiers.end()) {
                tier = it->second;
            } else {
                unread++;
                lookupFailed = lookupFailed || gddl::tierFailed(d.levelID);
            }

            // Hardest demon: by tier when rated, otherwise by in-game difficulty (rated always wins).
            int rank = tabForDifficulty(d.difficulty);
            if (tier > 0) {
                web.ratedDemons++;
                if (tier > web.hardestTier) {
                    web.hardestTier = tier;
                    web.hardestDifficulty = d.difficulty;
                    haveRatedHardest = true;
                }
            } else if (!haveRatedHardest && rank > hardestRank) {
                hardestRank = rank;
                web.hardestDifficulty = d.difficulty;
            }
            if (tier <= 0) continue;

            auto tit = tags.find(d.levelID);
            if (tit == tags.end() || tit->second.empty()) continue;
            auto const& list = tit->second; // sorted by votes, most first
            int total = 0;
            for (auto const& [tag, count] : list) total += std::max(0, count);
            if (total <= 0) continue;

            for (int a = 0; a < kAxisCount; a++) {
                int tagID = kAxes[a].tagID;
                for (size_t i = 0; i < list.size(); i++) {
                    if (list[i].first != tagID) continue;
                    float share = static_cast<float>(list[i].second) / static_cast<float>(total);
                    if (list[i].second > 0 && (share >= kShareThreshold || i < kTopTagsAlwaysCount)) {
                        axisTiers[a].push_back(tier);
                    }
                    break;
                }
            }
        }

        for (int a = 0; a < kAxisCount; a++) {
            auto& v = axisTiers[a];
            if (v.empty()) continue;
            std::sort(v.begin(), v.end(), std::greater<int>());
            static constexpr float weights[3] = {3.f, 2.f, 1.f};
            float sum = 0.f, wsum = 0.f;
            for (size_t i = 0; i < v.size() && i < 3; i++) {
                sum += weights[i] * static_cast<float>(v[i]);
                wsum += weights[i];
            }
            web.axes[a].value = sum / wsum;
            web.axes[a].levels = static_cast<int>(v.size());
            web.axes[a].hardest = v.front();
        }

        web.unlocked = web.ratedDemons >= kUnlockDemons;
        // Locked although the unread demons could still unlock it, and reading them failed.
        web.readFailed = !web.unlocked && lookupFailed && web.ratedDemons + unread >= kUnlockDemons;
        if (web.unlocked) {
            std::array<int, kAxisCount> order;
            std::iota(order.begin(), order.end(), 0);
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
                return web.axes[a].value > web.axes[b].value;
            });
            for (int i = 0; i < 3; i++) web.best[i] = order[i];
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
                return web.axes[a].value < web.axes[b].value;
            });
            for (int i = 0; i < 3; i++) web.weak[i] = order[i];

            // Markers only mean something once at least one axis has data.
            bool any = false;
            for (auto const& axis : web.axes) any = any || axis.value > 0.f;
            if (any) {
                for (int i : web.best) web.axes[i].strong = true;
                for (int i : web.weak) web.axes[i].weak = true;
            }
        }
        return web;
    }

    // ---- scan -----------------------------------------------------------------------
    namespace {
        struct ScanJob {
            std::vector<int> queue;
            size_t index = 0;
            int tierFailures = 0; // in a row
            int tagFailures = 0;  // in a row
        };

        void finishScan() {
            running() = false;
            notify();
            // The skill chart is complete now. A profile published during the scan (first launch) only had a part of it.
            // Does nothing without consent / auto-publish / a login, or when nothing changed.
            server::autoPublish();
        }

        bool needsTags(int id, std::unordered_map<int, int> const& tiers) {
            auto it = tiers.find(id);
            return it != tiers.end() && it->second > 0 && !gddl::cachedTags().contains(id);
        }

        // One request at a time: the next one is only sent from the previous one's main-thread callback.
        // A failed level is skipped and does not use up the session budget. Several failed tier lookups in a row end
        // the scan (a later scan() tries again). Failing tag lookups never stop the tiers from being read, which the
        // skill web needs to unlock: after several in a row, this scan just stops asking for tags.
        void step(std::shared_ptr<ScanJob> job) {
            auto wantsTags = [job](int id) {
                return job->tagFailures < gddl::kMaxConsecutiveFailures && needsTags(id, gddl::cachedTiers());
            };
            auto tiers = gddl::cachedTiers();
            // Skip levels with nothing left to ask.
            while (job->index < job->queue.size() && tiers.contains(job->queue[job->index])
                   && !wantsTags(job->queue[job->index])) {
                job->index++;
            }
            if (job->index >= job->queue.size() || usedLookups() >= kMaxNewLookups) return finishScan();
            int id = job->queue[job->index];
            bool needTier = !tiers.contains(id);

            auto advance = [job] {
                notify();
                job->index++;
                step(job);
            };
            auto tagsStep = [job, id, needTier, wantsTags, advance] {
                if (!wantsTags(id)) return advance();
                gddl::fetchTags(id, [job, needTier, advance](bool ok) {
                    if (ok) {
                        job->tagFailures = 0;
                        if (!needTier) usedLookups()++; // a level with a new tier is already counted
                    } else {
                        job->tagFailures++;
                    }
                    advance();
                });
            };

            if (needTier) {
                gddl::fetchTier(id, [job, tagsStep, advance](bool ok) {
                    if (!ok) {
                        if (++job->tierFailures >= gddl::kMaxConsecutiveFailures) return finishScan();
                        return advance();
                    }
                    job->tierFailures = 0;
                    usedLookups()++;
                    notify();
                    tagsStep();
                });
            } else {
                tagsStep();
            }
        }
    }

    void scan(std::function<void()> onChange) {
        listener() = std::move(onChange);
        if (running() || usedLookups() >= kMaxNewLookups) return;

        auto demons = profile::localDemons();
        // Hardest in-game difficulty first.
        std::stable_sort(demons.begin(), demons.end(), [](auto const& a, auto const& b) {
            return tabForDifficulty(a.difficulty) > tabForDifficulty(b.difficulty);
        });

        auto tiers = gddl::cachedTiers();
        auto job = std::make_shared<ScanJob>();
        for (auto const& d : demons) {
            if (!tiers.contains(d.levelID) || needsTags(d.levelID, tiers)) job->queue.push_back(d.levelID);
        }
        // Levels that already failed this session go last, so they cannot keep the others waiting.
        std::stable_partition(job->queue.begin(), job->queue.end(), [](int id) {
            return !gddl::tierFailed(id) && !gddl::tagsFailed(id);
        });
        if (job->queue.empty()) return;

        running() = true;
        step(job);
    }

    bool scanning() {
        return running();
    }

    // ---- recommendations ---------------------------------------------------------------
    namespace {
        using Hits = std::vector<gddl::SearchHit>;

        struct RecJob {
            Kind kind = Kind::Comfort;
            std::string difficulty;
            std::vector<int> tagIDs;
            int minRating = 0;
            int maxRating = 0;
            size_t index = 0;
            std::vector<Hits> lists;
            std::unordered_set<int> completed;
            std::vector<Rec> picked;
            size_t tagIndex = 0;
            std::function<void(std::vector<Rec>)> cb;
        };

        std::string searchKey(RecJob const& job, int tagID) {
            return fmt::format("adv-search2/{}/{}/{}-{}", job.difficulty, tagID, job.minRating, job.maxRating);
        }

        void storeHits(std::string const& key, Hits const& hits) {
            auto arr = matjson::Value::array();
            for (auto const& h : hits) {
                auto item = matjson::Value::object();
                item["i"] = h.id;
                item["n"] = h.name;
                item["t"] = h.tier;
                item["r"] = h.rating;
                arr.push(item);
            }
            cache::store(key, arr.dump(0));
        }

        std::optional<Hits> loadHits(std::string const& key) {
            auto raw = cache::load(key);
            if (!raw) return std::nullopt;
            auto json = matjson::parse(*raw);
            if (json.isErr() || !json.unwrap().isArray()) return std::nullopt;
            Hits hits;
            for (auto const& e : json.unwrap()) {
                gddl::SearchHit h;
                h.id = static_cast<int>(e["i"].asInt().unwrapOr(0));
                h.name = e["n"].asString().unwrapOr("");
                h.tier = static_cast<int>(e["t"].asInt().unwrapOr(0));
                h.rating = e["r"].asDouble().unwrapOr(0.0); // missing in older entries -> int tier only
                if (h.id > 0) hits.push_back(std::move(h));
            }
            return hits;
        }

        void finishRecs(std::shared_ptr<RecJob> job) {
            // Always asynchronous, so a caller never gets its callback re-entrantly (everything may be cached).
            geode::queueInMainThread([cb = std::move(job->cb), picked = std::move(job->picked)]() mutable {
                if (cb) cb(std::move(picked));
            });
        }

        // Fills tag1/tag2 of the picked levels, one request at a time (cached forever).
        void tagStep(std::shared_ptr<RecJob> job) {
            if (job->tagIndex >= job->picked.size()) return finishRecs(job);
            auto& rec = job->picked[job->tagIndex];

            auto apply = [job] {
                auto& r = job->picked[job->tagIndex];
                auto const& all = gddl::cachedTags();
                if (auto it = all.find(r.levelID); it != all.end()) {
                    if (it->second.size() > 0) r.tag1 = it->second[0].first;
                    if (it->second.size() > 1) r.tag2 = it->second[1].first;
                }
                job->tagIndex++;
                tagStep(job);
            };
            if (gddl::cachedTags().contains(rec.levelID)) return apply();
            gddl::fetchTags(rec.levelID, [apply](bool) { apply(); }); // failure: chips fall back, keep going
        }

        void merge(std::shared_ptr<RecJob> job) {
            // Round-robin across the skills, skip completed levels and duplicates.
            std::unordered_set<int> seen;
            size_t longest = 0;
            for (auto const& l : job->lists) longest = std::max(longest, l.size());
            for (size_t i = 0; i < longest && job->picked.size() < 3; i++) {
                for (size_t s = 0; s < job->lists.size() && job->picked.size() < 3; s++) {
                    if (i >= job->lists[s].size()) continue;
                    auto const& hit = job->lists[s][i];
                    if (job->completed.contains(hit.id) || !seen.insert(hit.id).second) continue;
                    Rec rec;
                    rec.levelID = hit.id;
                    rec.name = hit.name.empty() ? fmt::format("Level {}", hit.id) : hit.name;
                    rec.tier = hit.tier;
                    rec.rating = hit.rating;
                    rec.searchTag = job->tagIDs[s];
                    job->picked.push_back(std::move(rec));
                }
            }
            // The POSSIBLE HARDEST check reads tiers / ratings from the GDDL cache: store every pick's (from a fresh search
            // or the cached one), then drop the check's snapshot once.
            auto known = gddl::cachedTiers();
            for (auto const& rec : job->picked) {
                if (rec.tier <= 0) continue;
                if (rec.rating > 0.0) {
                    gddl::storeTier(rec.levelID, rec.tier, rec.rating);
                } else {
                    auto it = known.find(rec.levelID); // without a rating, never replace a tier that is already known
                    if (it == known.end() || it->second <= 0) gddl::storeTier(rec.levelID, rec.tier);
                }
            }
            hardest::invalidate();

            job->tagIndex = 0;
            tagStep(job);
        }

        void queryStep(std::shared_ptr<RecJob> job) {
            if (job->index >= job->tagIDs.size()) return merge(job);
            int tagID = job->tagIDs[job->index];
            auto key = searchKey(*job, tagID);

            // Fresh cache (24 h): no request.
            if (cache::age(key) < kSearchCacheSeconds) {
                if (auto hits = loadHits(key)) {
                    job->lists.push_back(std::move(*hits));
                    job->index++;
                    return queryStep(job);
                }
            }

            gddl::SearchParams params;
            params.topTagID = tagID;
            params.difficulty = job->difficulty;
            params.minRating = job->minRating;
            params.maxRating = job->maxRating;
            gddl::searchLevels(params, [job, key](bool ok, Hits hits) {
                if (ok) {
                    storeHits(key, hits);
                    job->lists.push_back(std::move(hits));
                } else if (auto stale = loadHits(key)) {
                    job->lists.push_back(std::move(*stale)); // fall back to the old result
                } else {
                    job->lists.emplace_back();
                }
                job->index++;
                queryStep(job);
            });
        }
    }

    void fetchRecommendations(Kind kind, int tab, Web const& web, std::function<void(std::vector<Rec>)> cb) {
        tab = std::clamp(tab, 0, kTabCount - 1);
        auto job = std::make_shared<RecJob>();
        job->kind = kind;
        job->difficulty = kTabNames[tab];
        job->cb = std::move(cb);
        for (int i = 0; i < 3; i++) {
            int axis = kind == Kind::Comfort ? web.best[i] : web.weak[i];
            job->tagIDs.push_back(kAxes[axis].tagID);
        }

        // Tier window only on the tab that matches the player's hardest demon difficulty.
        int h = web.hardestTier;
        if (h > 0 && tab == tabForDifficulty(web.hardestDifficulty)) {
            if (kind == Kind::Comfort) {
                job->minRating = std::max(1, h - 3);
                job->maxRating = h;
            } else {
                job->minRating = std::max(1, h - 4);
                job->maxRating = std::max(job->minRating, h - 1);
            }
        }

        for (auto const& d : profile::localDemons()) job->completed.insert(d.levelID);
        queryStep(job);
    }
}
