#include "ProfileService.hpp"
#include "Cache.hpp"
#include "Completions.hpp"
#include "GDDL.hpp"
#include "LevelNames.hpp"
#include "Pointercrate.hpp"
#include "Text.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <unordered_map>

using namespace geode::prelude;

namespace atlas::profile {
    namespace {
        // In-game order Easy < Medium < Hard < Insane < Extreme (difficulty values 7, 8, 6, 9, 10).
        int difficultyRank(int difficulty) {
            switch (difficulty) {
                case 7: return 1;
                case 8: return 2;
                case 6: return 3;
                case 9: return 4;
                case 10: return 5;
                default: return 0;
            }
        }
    }

    namespace {
        // Level Thumbnails service: GET <base>/thumbnail/<level id>/small (640x360 webp)
        constexpr char const* kThumbBase = "https://levelthumbs.prevter.me/thumbnail/";
        // Cap on GDDL lookups (hardest in-game demons first).
        constexpr size_t kMaxGddlLookups = 30;

        std::vector<int> gddlCandidates(std::vector<LocalDemon> demons) {
            auto list = pointercrate::cachedList();
            // Levels on the Pointercrate list are ranked by position, no GDDL lookup needed.
            std::erase_if(demons, [&](LocalDemon const& d) { return list.contains(d.levelID); });
            std::stable_sort(demons.begin(), demons.end(), [](LocalDemon const& a, LocalDemon const& b) {
                return difficultyRank(a.difficulty) > difficultyRank(b.difficulty);
            });
            std::vector<int> ids;
            for (auto const& d : demons) {
                if (ids.size() >= kMaxGddlLookups) break;
                ids.push_back(d.levelID);
            }
            return ids;
        }

        std::function<void()>& listener() {
            static std::function<void()> fn;
            return fn;
        }

        void notify() {
            if (listener()) listener()();
        }
    }

    RankKey rankKey(int pcPosition, int gddlTier, std::optional<double> rating, int difficulty) {
        if (pcPosition > 0) return {0, static_cast<double>(pcPosition), 0};
        double hardness = rating && *rating > 0.0 ? *rating : static_cast<double>(gddlTier);
        return {1, -hardness, -difficultyRank(difficulty)};
    }

    // Completed online demons from the player's save.
    // GameLevelManager::getCompletedLevels(false) is the same call the GDDL Integration mod uses.
    std::vector<LocalDemon> localDemons() {
        std::vector<LocalDemon> out;
        auto arr = GameLevelManager::sharedState()->getCompletedLevels(false);
        if (!arr) return out;
        std::unordered_map<int, size_t> seen; // level id -> index in out (GD can hold a level twice, e.g. a daily copy)
        for (auto level : CCArrayExt<GJGameLevel*>(arr)) {
            int id = level->m_levelID.value();
            if (id <= 0 || level->m_levelType == GJLevelType::Editor) continue;
            bool isDemon = level->m_demon.value() > 0 || level->m_stars.value() == 10;
            if (!isDemon) continue;
            LocalDemon d;
            d.levelID = id;
            d.name = text::sanitize(std::string(level->m_levelName.c_str()), false); // printable ASCII, as the font has it
            d.attempts = std::max(0, static_cast<int>(level->m_attempts.value()));
            // Same mapping the GDDL Integration mod uses: 0 = hard demon (6), 3..6 -> 7..10.
            int dd = level->m_demonDifficulty;
            d.difficulty = dd == 0 ? 6 : dd + 4;
            if (auto it = seen.find(id); it != seen.end()) {
                out[it->second].attempts = std::max(out[it->second].attempts, d.attempts);
                if (out[it->second].name.empty()) out[it->second].name = std::move(d.name);
                continue;
            }
            seen.emplace(id, out.size());
            out.push_back(std::move(d));
        }

        // GD drops the data (and name) of many levels: names remembered online, then the Pointercrate list.
        std::unordered_map<int, std::string> listed;
        bool listedBuilt = false;
        for (auto& d : out) {
            if (!d.name.empty()) continue;
            d.name = levelnames::remembered(d.levelID);
            if (!d.name.empty()) continue;
            if (!listedBuilt) {
                listedBuilt = true;
                for (auto const& demon : pointercrate::demons()) {
                    if (demon.levelID > 0) listed.emplace(demon.levelID, demon.name);
                }
            }
            if (auto it = listed.find(d.levelID); it != listed.end()) d.name = it->second;
        }
        return out;
    }

    std::vector<LocalDemon> countedDemons() {
        auto out = localDemons();
        std::erase_if(out, [](LocalDemon const& d) { return completions::isDisabled(d.levelID); });
        return out;
    }

    char const* difficultyName(int difficulty) {
        switch (difficulty) {
            case 7: return "Easy Demon";
            case 8: return "Medium Demon";
            case 9: return "Insane Demon";
            case 10: return "Extreme Demon";
            default: return "Hard Demon";
        }
    }

    ViewedPlayer viewedFromScore(GJUserScore* score) {
        ViewedPlayer v;
        if (!score) return v;
        v.username = std::string(score->m_userName.c_str());
        v.accountID = score->m_accountID;
        v.userID = score->m_userID;
        // Displayed icon (m_iconID + m_iconType); odd types (death effects etc.) and missing ids fall back to the cube.
        // The profile popup's score can carry a stale / 0 m_iconID for the cube: prefer m_playerCube for Cube.
        int type = static_cast<int>(score->m_iconType);
        if (type == 0 && score->m_playerCube > 0) {
            v.iconID = score->m_playerCube;
            v.iconType = 0;
        } else if (score->m_iconID > 0 && type >= 0 && type <= 8) {
            v.iconID = score->m_iconID;
            v.iconType = type;
        } else {
            v.iconID = score->m_playerCube > 0 ? score->m_playerCube : 1;
            v.iconType = 0;
        }
        v.color1 = score->m_color1;
        v.color2 = score->m_color2;
        v.glowColor = score->m_color3;
        v.glow = score->m_glowEnabled;
        v.stars = score->m_stars;
        v.demons = score->m_demons;
        v.moons = score->m_moons;
        v.globalRank = score->m_globalRank > 0 ? score->m_globalRank : std::max(0, score->m_playerRank);
        return v;
    }

    ViewedPlayer viewedFromServerKeys(std::map<int, std::string> const& kv) {
        auto num = [&](int key, int fallback = 0) {
            auto it = kv.find(key);
            return it == kv.end() || it->second.empty() ? fallback : std::atoi(it->second.c_str());
        };
        ViewedPlayer v;
        if (auto it = kv.find(1); it != kv.end()) v.username = it->second;
        v.userID = num(2);
        v.accountID = num(16);
        // getGJUsers20 has 9 (displayed icon) + 14 (type); getGJUserInfo20 has neither, only 21 = cube (accIcon).
        int id = num(9), type = num(14);
        int cube = num(21);
        if (id > 0 && type >= 0 && type <= 8) {
            v.iconID = id;
            v.iconType = type;
        } else if (cube > 0) {
            v.iconID = cube;
            v.iconType = 0;
        } else {
            v.iconID = 1;
            v.iconType = 0;
        }
        v.color1 = num(10);
        v.color2 = num(11);
        v.glowColor = num(51, v.color2);
        v.glow = num(28) > 0;
        v.stars = num(3);
        v.demons = num(4);
        v.moons = num(52);
        int rank = num(30);
        v.globalRank = rank > 0 ? rank : std::max(0, num(6));
        return v;
    }

    Snapshot buildViewed(ViewedPlayer const& p) {
        Snapshot s;
        s.username = p.username;
        s.accountID = p.accountID;
        s.loggedIn = true;
        s.hasStats = true;
        s.stats.stars = p.stars;
        s.stats.demons = p.demons;
        s.stats.moons = p.moons;
        s.stats.globalRank = p.globalRank;
        s.pcTop100 = pointercrate::top100Rank(p.username, p.accountID);
        s.pcKnown = true;
        s.pcRank = s.pcTop100;
        s.pcHighest = s.pcTop100; // current matched rank only
        return s;
    }

    Snapshot build() {
        Snapshot s;

        // --- identity (local, instant) ---
        auto acc = GJAccountManager::sharedState();
        auto gm = GameManager::sharedState();
        s.accountID = acc->m_accountID;
        s.loggedIn = s.accountID > 0;
        s.username = s.loggedIn ? std::string(acc->m_username.c_str()) : std::string(gm->m_playerName.c_str());

        // --- GD servers (cache) ---
        if (s.loggedIn) {
            if (auto stats = gdserver::cached(s.accountID)) {
                s.hasStats = true;
                s.stats = *stats;
            }
        }

        // --- Pointercrate rank (cache) + best ever ---
        // A name the known-accounts table gives to another account: nothing found by name belongs to this player.
        bool nameTaken = pointercrate::nameBelongsToOther(s.username, s.accountID);
        if (!s.username.empty() && !nameTaken) {
            if (auto r = pointercrate::cachedRank(s.username)) {
                s.pcKnown = true;
                s.pcRank = r->rank;
            }
        }
        // Top-100 name match: authoritative for the current rank.
        s.pcTop100 = pointercrate::top100Rank(s.username, s.accountID);
        if (s.pcTop100 > 0) {
            s.pcKnown = true;
            s.pcRank = s.pcTop100;
        }
        auto mod = Mod::get();
        int saved = mod->getSavedValue<int>("best-pointercrate-rank", 0);
        if (s.pcRank > 0 && (saved == 0 || s.pcRank < saved)) {
            saved = s.pcRank;
            mod->setSavedValue<int>("best-pointercrate-rank", saved);
        }
        int best = saved;
        int hof = nameTaken ? 0 : pointercrate::hallOfFameRank(s.username);
        if (hof > 0 && (best == 0 || hof < best)) best = hof;
        s.pcHighest = best;

        // --- top 3 hardest ---
        auto demons = countedDemons();
        s.completedDemons = static_cast<int>(demons.size());
        auto list = pointercrate::cachedList();
        auto tiers = gddl::cachedTiers();
        auto ratings = gddl::cachedRatings();

        struct Candidate {
            TopCard card;
            RankKey key; // lower sorts first
        };
        std::vector<Candidate> cands;
        for (auto const& d : demons) {
            Candidate c;
            c.card.filled = true;
            c.card.levelID = d.levelID;
            c.card.name = d.name;
            c.card.difficulty = d.difficulty;
            if (auto it = list.find(d.levelID); it != list.end()) {
                c.card.pcPosition = it->second.position;
                if (!it->second.name.empty()) c.card.name = it->second.name;
                c.card.thumbUrl = it->second.thumbnail;
            }
            if (auto it = tiers.find(d.levelID); it != tiers.end()) c.card.gddlTier = it->second;
            if (c.card.thumbUrl.empty()) {
                c.card.thumbUrl = fmt::format("{}{}/small", kThumbBase, d.levelID);
            }
            // Shared ranking (see rankKey): Pointercrate position, else exact GDDL rating / tier, then difficulty.
            std::optional<double> exact;
            if (auto it = ratings.find(d.levelID); it != ratings.end()) exact = it->second;
            c.key = rankKey(c.card.pcPosition, c.card.gddlTier, exact, c.card.difficulty);
            cands.push_back(std::move(c));
        }
        std::stable_sort(cands.begin(), cands.end(), [](Candidate const& a, Candidate const& b) {
            return a.key < b.key;
        });
        for (size_t i = 0; i < 3 && i < cands.size(); i++) {
            s.top[i] = cands[i].card;
        }
        return s;
    }

    void rememberLevelName(int levelID, std::string const& name) {
        if (levelID <= 0) return;
        // "Nothing found" has its own key: the "" entries that versions before 1.0.1 stored under lvl-name- came from
        // unread API v4 answers and are ignored.
        if (name.empty()) cache::store("lvl-name-none2-" + std::to_string(levelID), name);
        else levelnames::remember({{levelID, name}});
    }

    bool levelNameKnown(int levelID) {
        return !levelnames::remembered(levelID).empty() ||
               cache::load("lvl-name-none2-" + std::to_string(levelID)).has_value();
    }

    TopCard cardForLevel(int levelID) {
        TopCard c;
        c.levelID = levelID;
        c.filled = levelID > 0;
        if (levelID <= 0) return c;

        auto list = pointercrate::cachedList();
        if (auto it = list.find(levelID); it != list.end()) {
            c.pcPosition = it->second.position;
            c.name = it->second.name;
            c.thumbUrl = it->second.thumbnail;
        }
        if (c.name.empty()) c.name = levelnames::remembered(levelID);
        if (c.name.empty()) {
            // Only has data when the viewer has this level in their own save.
            if (auto glm = GameLevelManager::sharedState()) {
                if (auto level = glm->getSavedLevel(levelID)) c.name = text::sanitize(std::string(level->m_levelName.c_str()), false);
            }
        }
        auto tiers = gddl::cachedTiers();
        if (auto it = tiers.find(levelID); it != tiers.end()) c.gddlTier = it->second;
        if (c.thumbUrl.empty()) c.thumbUrl = fmt::format("{}{}/small", kThumbBase, levelID);
        c.difficulty = 0; // unknown here (ProfilePage::addCard then shows "No rating info" when there is no tier / position)
        return c;
    }

    void refresh(std::function<void()> onChange) {
        listener() = std::move(onChange);

        auto snap = build();

        // 0. Pointercrate top-100 (name match for the header / rank background)
        if (pointercrate::top100NeedsRefresh()) {
            pointercrate::fetchTop100([](bool ok) { if (ok) notify(); });
        }

        // 1. Pointercrate rank for this username
        if (pointercrate::rankNeedsRefresh(snap.username)) {
            pointercrate::fetchRank(snap.username, [](bool ok) { if (ok) notify(); });
        }

        // 2. GD servers (stars rank etc.)
        if (snap.loggedIn && gdserver::needsRefresh(snap.accountID)) {
            gdserver::fetch(snap.accountID, [](bool ok) { if (ok) notify(); });
        }

        // Names of the own top 3 that GD's save no longer has.
        std::vector<int> nameless;
        for (auto const& card : snap.top) {
            if (card.filled && card.name.empty()) nameless.push_back(card.levelID);
        }
        levelnames::resolve(nameless, [] { notify(); });

        // 3. Top 3 hardest: Pointercrate list first, then GDDL tiers for the rest.
        if (snap.completedDemons > 0) {
            auto startGddl = [] {
                auto ids = gddlCandidates(countedDemons());
                if (!ids.empty() && gddl::needsRefresh(ids)) {
                    gddl::fetchMissing(ids, [] { notify(); }, [] {});
                }
            };
            if (pointercrate::listNeedsRefresh() || pointercrate::listFetching()) { // a fetch already running (List tab) is joined, not repeated
                pointercrate::fetchList([startGddl](bool ok) {
                    if (ok) notify();
                    startGddl();
                });
            } else {
                startGddl();
            }
        }
    }
}
