#include "HardestCheck.hpp"
#include "GDDL.hpp"
#include "Pointercrate.hpp"
#include "ProfileService.hpp"

#include <Geode/Geode.hpp>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::hardest {
    namespace {
        struct Snapshot {
            bool valid = false;
            std::chrono::steady_clock::time_point at;
            std::unordered_set<int> beaten;
            bool hasAny = false;           // the player completed at least one online demon
            profile::RankKey best{1, 0.0, 0};
            bool bestHasInfo = false;      // the current hardest has a Pointercrate position or a GDDL tier / rating
            bool bestExact = false;        // ... and an exact GDDL rating
            int bestTier = 0;              // its int tier
            std::unordered_map<int, int> positions; // level id -> Pointercrate position
            std::unordered_map<int, int> tiers;
            std::unordered_map<int, double> ratings;
        };

        Snapshot& snap() {
            static Snapshot s;
            return s;
        }

        void rebuild(Snapshot& s) {
            s = Snapshot();
            s.valid = true;
            s.at = std::chrono::steady_clock::now();
            for (auto const& d : pointercrate::demons()) {
                if (d.levelID > 0) s.positions[d.levelID] = d.position;
            }
            s.tiers = gddl::cachedTiers();
            s.ratings = gddl::cachedRatings();

            for (auto const& d : profile::countedDemons()) {
                s.beaten.insert(d.levelID);
                int pos = 0, tier = 0;
                std::optional<double> exact;
                if (auto it = s.positions.find(d.levelID); it != s.positions.end()) pos = it->second;
                if (auto it = s.tiers.find(d.levelID); it != s.tiers.end()) tier = it->second;
                if (auto it = s.ratings.find(d.levelID); it != s.ratings.end()) exact = it->second;
                auto key = profile::rankKey(pos, tier, exact, d.difficulty);
                if (!s.hasAny || key < s.best) {
                    s.best = key;
                    s.hasAny = true;
                    s.bestHasInfo = pos > 0 || tier > 0 || (exact && *exact > 0.0);
                    s.bestExact = exact && *exact > 0.0;
                    s.bestTier = tier > 0 ? tier : (s.bestExact ? static_cast<int>(std::lround(*exact)) : 0);
                }
            }
        }

        Snapshot const& current() {
            auto& s = snap();
            auto now = std::chrono::steady_clock::now();
            if (!s.valid || now - s.at >= std::chrono::seconds(1)) rebuild(s);
            return s;
        }
    }

    void invalidate() {
        snap().valid = false;
    }

    Verdict check(int levelID, int gdDifficulty) {
        if (levelID <= 0) return Verdict::Unknown;
        auto const& s = current();
        if (s.beaten.contains(levelID)) return Verdict::Beaten;
        if (gdDifficulty < 6 || gdDifficulty > 10) return Verdict::Unknown;
        if (!s.hasAny) return Verdict::PossibleHardest;

        int pos = 0, tier = 0;
        std::optional<double> exact;
        if (auto it = s.positions.find(levelID); it != s.positions.end()) pos = it->second;
        if (auto it = s.tiers.find(levelID); it != s.tiers.end()) tier = it->second;
        if (auto it = s.ratings.find(levelID); it != s.ratings.end()) exact = it->second;

        bool levelHasInfo = pos > 0 || tier > 0 || (exact && *exact > 0.0);
        if (!levelHasInfo && s.bestHasInfo) return Verdict::Unknown;

        // Rounding trap: with an exact rating on one side only (17.43 against a bare "17") the decimals would invent a
        // difference. Off the Pointercrate list both sides are then compared as int tiers; the same tier = no tag.
        bool levelExact = exact && *exact > 0.0;
        if (pos <= 0 && std::get<0>(s.best) == 1 && s.bestHasInfo && levelExact != s.bestExact) {
            int levelTier = tier > 0 ? tier : static_cast<int>(std::lround(*exact));
            return levelTier > s.bestTier ? Verdict::PossibleHardest : Verdict::NotHarder;
        }

        auto key = profile::rankKey(pos, tier, exact, gdDifficulty);
        return key < s.best ? Verdict::PossibleHardest : Verdict::NotHarder;
    }

    int demonDifficultyOf(GJGameLevel* level) {
        if (!level) return 0;
        if (level->m_levelType == GJLevelType::Editor) return 0;
        bool isDemon = level->m_demon.value() > 0 || level->m_stars.value() == 10;
        if (!isDemon) return 0;
        int dd = level->m_demonDifficulty;
        return dd == 0 ? 6 : dd + 4; // same mapping as profile::localDemons
    }

    Verdict checkLevel(GJGameLevel* level) {
        if (!level) return Verdict::Unknown;
        int id = level->m_levelID.value();
        return check(id, demonDifficultyOf(level));
    }

    void fetchTierIfMissing(int levelID, std::function<void()> done) {
        static std::unordered_set<int> attempted;
        if (levelID <= 0 || !gddl::needsFetch(levelID)) return;
        if (!attempted.insert(levelID).second) return;
        gddl::fetchTier(levelID, [levelID, done = std::move(done)](bool ok) {
            if (!ok) {
                attempted.erase(levelID); // the next time the level is opened it is asked again
                return;
            }
            invalidate();
            if (done) done();
        });
    }
}
