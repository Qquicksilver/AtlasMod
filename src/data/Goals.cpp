#include "Goals.hpp"
#include "Completions.hpp"
#include "GDDL.hpp"
#include "LevelNames.hpp"
#include "ProfileService.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <ctime>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::goals {
    namespace {
        constexpr char const* kTargetIdKey = "goals-target-id";
        constexpr char const* kTargetNameKey = "goals-target-name";
        constexpr char const* kListKey = "goals-list";

        bool leap(int y) {
            return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        }

        // The baseline of a goal: EVERY completion in the save, disabled ones too. Otherwise "disable, set the goal,
        // enable again" would count an old completion as a new one.
        std::vector<int> completedIDs() {
            std::vector<int> ids;
            for (auto const& d : profile::localDemons()) ids.push_back(d.levelID);
            std::sort(ids.begin(), ids.end());
            return ids;
        }
    }

    Today today() {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        Today out;
        out.year = tm.tm_year + 1900;
        out.month = tm.tm_mon + 1;
        int total = leap(out.year) ? 366 : 365;
        out.daysLeft = std::max(0, total - (tm.tm_yday + 1));
        return out;
    }

    // ---- target ----
    int targetID() {
        return static_cast<int>(Mod::get()->getSavedValue<int64_t>(kTargetIdKey, 0));
    }

    std::string targetName() {
        return Mod::get()->getSavedValue<std::string>(kTargetNameKey, "");
    }

    void setTarget(int id, std::string const& name) {
        Mod::get()->setSavedValue<int64_t>(kTargetIdKey, id);
        Mod::get()->setSavedValue<std::string>(kTargetNameKey, name);
    }

    // ---- storage ----
    std::vector<Goal> load() {
        std::vector<Goal> out;
        auto raw = Mod::get()->getSavedValue<std::string>(kListKey, "");
        if (raw.empty()) return out;
        auto json = matjson::parse(raw);
        if (json.isErr() || !json.unwrap().isArray()) return out;
        for (auto const& e : json.unwrap()) {
            Goal g;
            g.year = static_cast<int>(e["year"].asInt().unwrapOr(0));
            if (g.year <= 0) continue;
            g.kind = e["kind"].asInt().unwrapOr(1) == 0 ? Kind::Level : Kind::Tier;
            g.levelID = static_cast<int>(e["levelID"].asInt().unwrapOr(0));
            g.levelName = e["levelName"].asString().unwrapOr("");
            g.targetTier = static_cast<int>(e["targetTier"].asInt().unwrapOr(0));
            g.startHardestTier = static_cast<int>(e["startHardestTier"].asInt().unwrapOr(0));
            if (e["baselineIDs"].isArray()) {
                for (auto const& id : e["baselineIDs"]) g.baselineIDs.push_back(static_cast<int>(id.asInt().unwrapOr(0)));
            }
            g.completed = e["completed"].asBool().unwrapOr(false);
            g.completedLevelID = static_cast<int>(e["completedLevelID"].asInt().unwrapOr(0));
            g.completedLevelName = e["completedLevelName"].asString().unwrapOr("");
            g.completedTier = static_cast<int>(e["completedTier"].asInt().unwrapOr(0));
            g.bestTierThatYear = static_cast<int>(e["bestTierThatYear"].asInt().unwrapOr(0));
            out.push_back(std::move(g));
        }
        return out;
    }

    void save(std::vector<Goal> const& goals) {
        auto arr = matjson::Value::array();
        for (auto const& g : goals) {
            auto o = matjson::Value::object();
            o["year"] = g.year;
            o["kind"] = g.kind == Kind::Level ? 0 : 1;
            o["levelID"] = g.levelID;
            o["levelName"] = g.levelName;
            o["targetTier"] = g.targetTier;
            o["startHardestTier"] = g.startHardestTier;
            auto ids = matjson::Value::array();
            for (int id : g.baselineIDs) ids.push(id);
            o["baselineIDs"] = ids;
            o["completed"] = g.completed;
            o["completedLevelID"] = g.completedLevelID;
            o["completedLevelName"] = g.completedLevelName;
            o["completedTier"] = g.completedTier;
            o["bestTierThatYear"] = g.bestTierThatYear;
            arr.push(o);
        }
        Mod::get()->setSavedValue<std::string>(kListKey, arr.dump(0));
    }

    bool setGoal(int year, Kind kind, int levelID, std::string const& levelName, int targetTier) {
        auto list = load();
        Goal* existing = nullptr;
        for (auto& g : list) {
            if (g.year == year) existing = &g;
        }
        if (existing && existing->completed) return false;

        Goal g;
        g.year = year;
        g.kind = kind;
        g.levelID = kind == Kind::Level ? levelID : 0;
        g.levelName = kind == Kind::Level ? levelName : "";
        g.targetTier = std::clamp(targetTier, 1, kMaxTier);
        g.baselineIDs = completedIDs();
        g.startHardestTier = 0;
        auto tiers = gddl::cachedTiers();
        for (int id : g.baselineIDs) {
            if (completions::isDisabled(id)) continue;
            if (auto it = tiers.find(id); it != tiers.end()) g.startHardestTier = std::max(g.startHardestTier, it->second);
        }
        if (existing) g.bestTierThatYear = existing->bestTierThatYear;

        if (existing) *existing = std::move(g);
        else list.push_back(std::move(g));
        std::sort(list.begin(), list.end(), [](Goal const& a, Goal const& b) { return a.year < b.year; });
        save(list);
        return true;
    }

    Summary evaluate() {
        Summary sum;
        auto demons = profile::countedDemons();
        auto tiers = gddl::cachedTiers();
        auto tierOf = [&](int id) {
            auto it = tiers.find(id);
            return it == tiers.end() ? -1 : it->second; // -1 = not looked up yet, 0 = GDDL has no tier
        };

        // Hardest = best shared rank key (exact GDDL rating when cached, else tier, then in-game difficulty). Only levels
        // with a tier count here; the displayed value stays the rounded int tier.
        auto ratings = gddl::cachedRatings();
        std::optional<profile::RankKey> bestKey;
        for (auto const& d : demons) {
            int t = tierOf(d.levelID);
            if (t <= 0) continue;
            std::optional<double> exact;
            if (auto it = ratings.find(d.levelID); it != ratings.end()) exact = it->second;
            auto key = profile::rankKey(0, t, exact, d.difficulty);
            if (!bestKey || key < *bestKey) {
                bestKey = key;
                sum.hardestTier = t;
                sum.hardestID = d.levelID;
                sum.hardestName = d.name;
            }
        }

        int year = today().year;
        auto list = load();
        bool dirty = false;
        std::vector<int> all = completedIDs();
        std::unordered_set<int> pending;

        for (auto& g : list) {
            if (g.year > year) {
                // Not started yet: only completions from its own year on count, so keep the snapshot current.
                if (g.baselineIDs != all) {
                    g.baselineIDs = all;
                    dirty = true;
                }
                continue;
            }
            // History, and every achieved goal: it stays achieved, also when the level that did it is disabled later.
            if (g.year < year || g.completed) continue;

            std::unordered_set<int> baseline(g.baselineIDs.begin(), g.baselineIDs.end());
            int bestTier = g.bestTierThatYear;
            // A disabled new completion may be where the stored best came from: start over from the counted ones.
            for (int id : all) {
                if (bestTier > 0 && completions::isDisabled(id) && !baseline.contains(id) && tierOf(id) >= bestTier) bestTier = 0;
            }
            int doneID = 0, doneTier = -1;
            std::string doneName;
            for (auto const& d : demons) {
                if (baseline.contains(d.levelID)) continue;
                int t = tierOf(d.levelID);
                if (t < 0) {
                    pending.insert(d.levelID);
                    t = 0;
                }
                bestTier = std::max(bestTier, t);
                bool isTarget = g.kind == Kind::Level && d.levelID == g.levelID;
                bool tierOk = t > 0 && t >= g.targetTier;
                if ((isTarget || tierOk) && t > doneTier) {
                    doneID = d.levelID;
                    doneName = d.name;
                    doneTier = t;
                }
            }
            if (bestTier != g.bestTierThatYear) {
                g.bestTierThatYear = bestTier;
                dirty = true;
            }
            if (doneID > 0) {
                g.completed = true;
                g.completedLevelID = doneID;
                g.completedLevelName = doneName;
                g.completedTier = doneTier > 0 ? doneTier : (g.kind == Kind::Level && doneID == g.levelID ? g.targetTier : 0);
                dirty = true;
                sum.changed = true;
            }
        }

        // Only the current year's open goal waits on unknown tiers.
        sum.pendingIDs.assign(pending.begin(), pending.end());
        std::sort(sum.pendingIDs.begin(), sum.pendingIDs.end());
        if (dirty) save(list);
        return sum;
    }

    std::string title(Goal const& g) {
        if (g.kind == Kind::Level) {
            auto name = g.levelName.empty() ? levelnames::remembered(g.levelID) : g.levelName;
            return fmt::format("Beat {} or harder", name.empty() ? fmt::format("Level {}", g.levelID) : name);
        }
        return fmt::format("Beat a Tier {} demon", g.targetTier);
    }

    std::string subtitle(Goal const& g) {
        return fmt::format("Target: GDDL Tier {} - any demon at Tier {} or above counts", g.targetTier, g.targetTier);
    }
}
