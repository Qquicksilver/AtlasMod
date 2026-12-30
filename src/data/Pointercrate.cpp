#include "Pointercrate.hpp"
#include "KnownAccounts.hpp"
#include "Cache.hpp"
#include "Http.hpp"
#include "Text.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <ctime>
#include <limits>
#include <memory>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::pointercrate {
    static constexpr char const* kRankingUrl = "https://pointercrate.com/api/v1/players/ranking/";
    static constexpr char const* kListUrl = "https://pointercrate.com/api/v2/demons/listed/";
    static constexpr char const* kListKey = "pc-list2";        // part 1: Main + Extended (positions 1..~200)
    static constexpr char const* kLegacyKey = "pc-list-legacy2"; // part 2: Legacy (positions 151+)
    static constexpr char const* kTop100Key = "pc-top100";
    static constexpr char const* kFirstSeenKey = "pc-first-seen";

    Tier tierForRank(int rank) {
        if (rank <= 0) return Tier::None;
        if (rank == 1) return Tier::Chromatic;
        if (rank <= 3) return Tier::Diamond;
        if (rank <= 10) return Tier::Gold;
        if (rank <= 25) return Tier::Silver;
        if (rank <= 100) return Tier::Bronze;
        return Tier::None;
    }

    char const* tierName(Tier tier) {
        switch (tier) {
            case Tier::Bronze: return "Bronze";
            case Tier::Silver: return "Silver";
            case Tier::Gold: return "Gold";
            case Tier::Diamond: return "Diamond";
            case Tier::Chromatic: return "Chromatic";
            default: return "Unranked";
        }
    }

    // name (as typed in GD) -> best rank ever held. Fill in later, e.g.
    //   {"SomePlayer", 12},
    static std::unordered_map<std::string, int> const& hallOfFame() {
        static std::unordered_map<std::string, int> const map = {};
        return map;
    }

    int hallOfFameRank(std::string const& name) {
        auto it = hallOfFame().find(utils::string::toLower(name));
        return it == hallOfFame().end() ? 0 : it->second;
    }

    // ---- rank ------------------------------------------------------------

    static std::string rankKey(std::string const& name) {
        return "pc-rank/" + utils::string::toLower(name);
    }

    std::optional<RankResult> cachedRank(std::string const& name) {
        auto raw = cache::load(rankKey(name));
        if (!raw) return std::nullopt;
        auto json = matjson::parse(*raw);
        if (json.isErr()) return std::nullopt;
        RankResult r;
        r.rank = static_cast<int>(json.unwrap()["rank"].asInt().unwrapOr(0));
        return r;
    }

    bool rankNeedsRefresh(std::string const& name) {
        return !name.empty() && cache::shouldRefresh(rankKey(name));
    }

    void fetchRank(std::string const& name, std::function<void(bool)> done) {
        auto key = rankKey(name);
        cache::markAttempt(key);

        http::Request req;
        req.url = kRankingUrl;
        req.userAgent = "Atlas-GeodeMod";
        req.expectJson = true;
        req.timeoutSecs = 15;
        req.params.emplace_back("name_contains", name);
        req.params.emplace_back("limit", "100");

        http::send(std::move(req), [key, name, done = std::move(done)](web::WebResponse res) mutable {
            if (!res.ok()) return done(false);
            auto json = res.json();
            if (json.isErr() || !json.unwrap().isArray()) return done(false);

            // Exact (case-insensitive) name match only.
            auto wanted = utils::string::toLower(name);
            int rank = 0;
            for (auto const& entry : json.unwrap()) {
                auto entryName = entry["name"].asString().unwrapOr("");
                if (utils::string::toLower(entryName) == wanted) {
                    rank = static_cast<int>(entry["rank"].asInt().unwrapOr(0));
                    break;
                }
            }

            auto out = matjson::Value::object();
            out["rank"] = rank;
            cache::store(key, out.dump(0));
            done(true);
        });
    }

    // ---- top 100 ---------------------------------------------------------------
    namespace {
        struct TopStore {
            bool loaded = false;
            bool active = false;
            std::vector<RankedPlayer> list;
            std::vector<std::function<void(bool)>> waiters;
        };
        TopStore& topStore() {
            static TopStore s;
            return s;
        }

        std::string asciiLower(std::string s) {
            for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            return s;
        }

        std::string trimSpaces(std::string const& s) {
            size_t a = 0, b = s.size();
            while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
            while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
            return s.substr(a, b - a);
        }

        std::string encodeTop(std::vector<RankedPlayer> const& list) {
            auto arr = matjson::Value::array();
            for (auto const& p : list) {
                auto o = matjson::Value::object();
                o["rank"] = p.rank;
                o["id"] = p.id;
                o["name"] = p.name;
                o["score"] = p.score;
                o["banned"] = p.banned;
                o["nationality"] = p.nationality;
                arr.push(o);
            }
            return arr.dump(0);
        }

        // Works for the live response and for the cache (same keys). nationality may be null, a string or an object.
        std::vector<RankedPlayer> parseTop(matjson::Value const& json) {
            std::vector<RankedPlayer> out;
            if (!json.isArray()) return out;
            for (auto const& e : json) {
                RankedPlayer p;
                p.rank = static_cast<int>(e["rank"].asInt().unwrapOr(0));
                p.id = static_cast<int>(e["id"].asInt().unwrapOr(0));
                p.name = text::sanitize(e["name"].asString().unwrapOr(""), false); // text shown in labels: printable ASCII only
                p.score = e["score"].asDouble().unwrapOr(0.0);
                p.banned = e["banned"].asBool().unwrapOr(false);
                auto const& n = e["nationality"];
                if (n.isString()) p.nationality = n.asString().unwrapOr("");
                else if (n.isObject()) p.nationality = n["nation"].asString().unwrapOr("");
                if (p.rank > 0 && !p.name.empty()) out.push_back(std::move(p));
            }
            return out;
        }

        void ensureTopLoaded() {
            auto& s = topStore();
            if (s.loaded) return;
            s.loaded = true;
            if (auto raw = cache::load(kTop100Key)) {
                auto json = matjson::parse(*raw);
                if (json.isOk()) s.list = parseTop(json.unwrap());
            }
        }
    }

    std::vector<RankedPlayer> const& top100() {
        ensureTopLoaded();
        return topStore().list;
    }

    bool top100NeedsRefresh() {
        return !topStore().active && cache::shouldRefresh(kTop100Key, cache::kTop100RefreshSeconds);
    }

    bool top100Fetching() {
        return topStore().active;
    }

    int64_t top100Age() {
        return cache::age(kTop100Key);
    }

    void fetchTop100(std::function<void(bool)> done) {
        auto& s = topStore();
        if (done) s.waiters.push_back(std::move(done));
        if (s.active) return; // joined the request in flight
        s.active = true;
        cache::markAttempt(kTop100Key);

        http::Request req;
        req.url = kRankingUrl;
        req.userAgent = "Atlas-GeodeMod";
        req.expectJson = true;
        req.timeoutSecs = 15;
        req.params.emplace_back("limit", "100");

        http::send(std::move(req), [](web::WebResponse res) {
            auto& st = topStore();
            bool ok = false;
            if (res.ok()) {
                auto json = res.json();
                if (json.isOk() && json.unwrap().isArray()) {
                    auto list = parseTop(json.unwrap());
                    if (!list.empty()) {
                        cache::store(kTop100Key, encodeTop(list));
                        ensureTopLoaded();
                        st.list = std::move(list);
                        ok = true;
                    }
                }
            }
            // On failure the cache (and the in-memory copy) stay as they were.
            st.active = false;
            auto waiters = std::move(st.waiters);
            st.waiters.clear();
            for (auto& w : waiters) w(ok);
        });
    }

    std::string stripClanTag(std::string const& name) {
        std::string s = trimSpaces(name);
        if (!s.empty() && s[0] == '[') {
            auto close = s.find(']');
            if (close != std::string::npos) {
                size_t i = close + 1;
                while (i < s.size() && s[i] == ' ') i++;
                s = s.substr(i);
            }
        }
        return trimSpaces(s);
    }

    int top100Rank(std::string const& gdUsername, int accountID) {
        auto wanted = asciiLower(trimSpaces(gdUsername));
        return accounts::bestRank(top100(), accounts::kKnownAccounts, accountID, [&](RankedPlayer const& p) {
            return !wanted.empty() && asciiLower(stripClanTag(p.name)) == wanted;
        });
    }

    bool nameBelongsToOther(std::string const& gdUsername, int accountID) {
        auto wanted = asciiLower(trimSpaces(gdUsername));
        if (wanted.empty()) return false;
        for (auto const& p : top100()) {
            int owner = accounts::accountFor(accounts::kKnownAccounts, p.id);
            if (owner > 0 && owner != accountID && asciiLower(stripClanTag(p.name)) == wanted) return true;
        }
        return false;
    }

    // ---- former #1 -----------------------------------------------------------
    // GD level ids of levels that were ever #1 on the list. EMPTY ON PURPOSE: the user will provide the list.
    // Example once filled: {18533341, 86407629}. A level in here shows "Initially placed at #1" on its List row.
    static std::unordered_set<int> const kFormerNumberOne = {};

    bool isFormerNumberOne(int levelID) {
        return levelID > 0 && kFormerNumberOne.contains(levelID);
    }

    // ---- demon list --------------------------------------------------------
    namespace {
        constexpr int kPageLimit = 100; // largest allowed `limit` (pointercrate-core pagination.rs:8)
        constexpr int kMaxPages = 20;   // safety net

        struct Store {
            bool loaded = false;
            bool mergedValid = false;
            std::vector<ListedDemon> part1, part2, merged;
        };

        Store& store() {
            static Store s;
            return s;
        }

        // Compact keys: the list is stored as JSON text in a Mod saved value.
        std::string encode(std::vector<ListedDemon> const& list) {
            auto arr = matjson::Value::array();
            for (auto const& d : list) {
                auto o = matjson::Value::object();
                o["i"] = d.id;
                o["p"] = d.position;
                o["l"] = d.levelID;
                o["r"] = d.requirement;
                o["n"] = d.name;
                o["a"] = d.publisher;
                o["v"] = d.verifier;
                o["y"] = d.video;
                o["t"] = d.thumbnail;
                arr.push(o);
            }
            return arr.dump(0);
        }

        std::vector<ListedDemon> decode(std::optional<std::string> const& raw) {
            std::vector<ListedDemon> out;
            if (!raw) return out;
            auto json = matjson::parse(*raw);
            if (json.isErr() || !json.unwrap().isArray()) return out;
            for (auto const& e : json.unwrap()) {
                ListedDemon d;
                d.id = static_cast<int>(e["i"].asInt().unwrapOr(0));
                d.position = static_cast<int>(e["p"].asInt().unwrapOr(0));
                d.levelID = static_cast<int>(e["l"].asInt().unwrapOr(0));
                d.requirement = static_cast<int>(e["r"].asInt().unwrapOr(0));
                d.name = text::sanitize(e["n"].asString().unwrapOr(""), false);
                d.publisher = text::sanitize(e["a"].asString().unwrapOr(""), false);
                d.verifier = text::sanitize(e["v"].asString().unwrapOr(""), false);
                d.video = e["y"].asString().unwrapOr("");
                d.thumbnail = e["t"].asString().unwrapOr("");
                if (d.position > 0) out.push_back(std::move(d));
            }
            return out;
        }

        void ensureLoaded() {
            auto& s = store();
            if (s.loaded) return;
            s.loaded = true;
            s.part1 = decode(cache::load(kListKey));
            s.part2 = decode(cache::load(kLegacyKey));
            s.mergedValid = false;
        }

        void rebuildMerged() {
            auto& s = store();
            s.merged.clear();
            // Legacy (part 2) wins for positions > 150 and for ids it contains.
            std::unordered_set<int> legacyIDs;
            for (auto const& d : s.part2) legacyIDs.insert(d.id);
            for (auto const& d : s.part1) {
                if (!s.part2.empty() && d.position > kExtendedEnd) continue;
                if (legacyIDs.contains(d.id)) continue;
                s.merged.push_back(d);
            }
            for (auto const& d : s.part2) s.merged.push_back(d);
            std::stable_sort(s.merged.begin(), s.merged.end(), [](ListedDemon const& a, ListedDemon const& b) {
                return a.position < b.position;
            });
            s.mergedValid = true;
        }

        // ---- first seen ----
        std::unordered_map<int, FirstSeen>& firstSeenMap() {
            static std::unordered_map<int, FirstSeen> map;
            static bool loaded = false;
            if (!loaded) {
                loaded = true;
                auto mod = Mod::get();
                if (mod->hasSavedValue(kFirstSeenKey)) {
                    auto json = matjson::parse(mod->getSavedValue<std::string>(kFirstSeenKey));
                    if (json.isOk() && json.unwrap().isArray()) {
                        for (auto const& e : json.unwrap()) {
                            int id = static_cast<int>(e["i"].asInt().unwrapOr(0));
                            if (id <= 0) continue;
                            FirstSeen f;
                            f.position = static_cast<int>(e["p"].asInt().unwrapOr(0));
                            f.date = e["d"].asString().unwrapOr("");
                            map[id] = std::move(f);
                        }
                    }
                }
            }
            return map;
        }

        std::string todayUtc() {
            std::time_t t = std::time(nullptr);
            std::tm tm{};
#ifdef _WIN32
            gmtime_s(&tm, &t);
#else
            gmtime_r(&t, &tm);
#endif
            char buf[16] = {};
            std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
            return buf;
        }

        void recordFirstSeen(std::vector<ListedDemon> const& list) {
            auto& map = firstSeenMap();
            std::string today = todayUtc();
            bool changed = false;
            for (auto const& d : list) {
                if (d.id <= 0 || map.contains(d.id)) continue;
                map[d.id] = FirstSeen{d.position, today};
                changed = true;
            }
            if (!changed) return;
            auto arr = matjson::Value::array();
            for (auto const& [id, f] : map) {
                auto o = matjson::Value::object();
                o["i"] = id;
                o["p"] = f.position;
                o["d"] = f.date;
                arr.push(o);
            }
            Mod::get()->setSavedValue<std::string>(kFirstSeenKey, arr.dump(0));
        }

        // ---- fetching ----
        struct Flight {
            bool active = false;
            bool failed = false;
            std::vector<std::function<void(bool)>> waiters;
        };

        Flight& flight(bool legacy) {
            static Flight part1, part2;
            return legacy ? part2 : part1;
        }

        struct Job {
            bool legacy = false;
            int after = 0; // exclusive position cursor
            int pages = 0;
            std::vector<ListedDemon> got;
        };

        ListedDemon parseDemon(matjson::Value const& e) {
            ListedDemon d;
            d.id = static_cast<int>(e["id"].asInt().unwrapOr(0));
            d.position = static_cast<int>(e["position"].asInt().unwrapOr(0));
            d.name = text::sanitize(e["name"].asString().unwrapOr(""), false);
            d.requirement = static_cast<int>(e["requirement"].asInt().unwrapOr(0));
            d.video = e["video"].asString().unwrapOr("");         // null when hidden
            d.thumbnail = e["thumbnail"].asString().unwrapOr("");
            d.publisher = text::sanitize(e["publisher"]["name"].asString().unwrapOr(""), false);
            d.verifier = text::sanitize(e["verifier"]["name"].asString().unwrapOr(""), false);
            d.levelID = static_cast<int>(e["level_id"].asInt().unwrapOr(0)); // null -> 0
            return d;
        }

        void finish(bool legacy, bool ok, std::vector<ListedDemon> got) {
            auto& f = flight(legacy);
            f.active = false;
            f.failed = !ok;
            if (ok) {
                ensureLoaded();
                auto& s = store();
                recordFirstSeen(got);
                cache::store(legacy ? kLegacyKey : kListKey, encode(got));
                (legacy ? s.part2 : s.part1) = std::move(got);
                s.mergedValid = false;
            }
            auto waiters = std::move(f.waiters);
            f.waiters.clear();
            for (auto& w : waiters) {
                if (w) w(ok);
            }
        }

        void requestPage(std::shared_ptr<Job> job) {
            http::Request req;
            req.url = kListUrl;
            req.userAgent = "Atlas-GeodeMod";
            req.expectJson = true;
            req.timeoutSecs = 20;
            req.params.emplace_back("limit", std::to_string(kPageLimit));
            if (job->after > 0) req.params.emplace_back("after", std::to_string(job->after));

            http::send(std::move(req), [job](web::WebResponse res) mutable {
                // Nothing in the cache or the UI is touched unless the whole fetch succeeds.
                if (!res.ok()) return finish(job->legacy, false, {});
                auto json = res.json();
                if (json.isErr() || !json.unwrap().isArray()) return finish(job->legacy, false, {});
                auto const& page = json.unwrap();

                int last = job->after;
                for (auto const& e : page) {
                    auto d = parseDemon(e);
                    if (d.position <= job->after) continue;
                    last = std::max(last, d.position);
                    job->got.push_back(std::move(d));
                }

                // The list is position-paginated (`after` = exclusive position). A page shorter than the limit is the
                // end. Part 1 also stops once position 150 is covered; Legacy runs to the end.
                bool shortPage = page.size() < static_cast<size_t>(kPageLimit);
                bool enough = !job->legacy && last >= kExtendedEnd;
                bool stuck = last <= job->after;
                if (shortPage || enough || stuck || ++job->pages >= kMaxPages) {
                    return finish(job->legacy, true, std::move(job->got));
                }
                job->after = last;
                requestPage(job);
            });
        }

        void startFetch(bool legacy, std::function<void(bool)> done) {
            auto& f = flight(legacy);
            if (done) f.waiters.push_back(std::move(done));
            if (f.active) return; // coalesced: the running request will call every waiter
            f.active = true;
            f.failed = false;
            cache::markAttempt(legacy ? kLegacyKey : kListKey);
            auto job = std::make_shared<Job>();
            job->legacy = legacy;
            job->after = legacy ? kExtendedEnd : 0;
            requestPage(job);
        }
    }

    std::vector<ListedDemon> const& demons() {
        ensureLoaded();
        if (!store().mergedValid) rebuildMerged();
        return store().merged;
    }

    std::unordered_map<int, ListedDemon> cachedList() {
        std::unordered_map<int, ListedDemon> out;
        for (auto const& d : demons()) {
            if (d.levelID > 0) out[d.levelID] = d;
        }
        return out;
    }

    int64_t listAge() { return cache::age(kListKey); }
    int64_t legacyAge() { return cache::age(kLegacyKey); }
    bool legacyLoaded() { return cache::load(kLegacyKey).has_value(); }

    bool listNeedsRefresh() {
        return !flight(false).active && cache::shouldRefresh(kListKey, cache::kListRefreshSeconds);
    }

    bool legacyNeedsRefresh() {
        return !flight(true).active && cache::shouldRefresh(kLegacyKey, cache::kListRefreshSeconds);
    }

    bool listFetching() { return flight(false).active; }
    bool legacyFetching() { return flight(true).active; }
    bool listFailed() { return flight(false).failed; }
    bool legacyFailed() { return flight(true).failed; }

    void fetchList(std::function<void(bool)> done) {
        startFetch(false, std::move(done));
    }

    void fetchLegacy(std::function<void(bool)> done) {
        startFetch(true, std::move(done));
    }

    std::optional<FirstSeen> firstSeen(int pointercrateID) {
        auto& map = firstSeenMap();
        auto it = map.find(pointercrateID);
        if (it == map.end()) return std::nullopt;
        return it->second;
    }
}
