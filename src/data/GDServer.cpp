#include "GDServer.hpp"
#include "Cache.hpp"
#include "Http.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <cstdlib>
#include <map>

using namespace geode::prelude;

namespace atlas::gdserver {
    // Public secret for the user endpoints (confirmed in gddocs).
    static constexpr char const* kSecret = "Wmfd2893gb7";
    static constexpr char const* kUrl = "http://www.boomlings.com/database/getGJUserInfo20.php";

    static std::string cacheKey(int accountID) {
        return fmt::format("gd-user/{}", accountID);
    }

    // "1:name:2:123:..." -> {1: "name", 2: "123", ...}
    static std::map<int, std::string> parseKeyValues(std::string const& body) {
        std::map<int, std::string> out;
        std::vector<std::string> parts;
        size_t start = 0;
        while (true) {
            auto pos = body.find(':', start);
            if (pos == std::string::npos) {
                parts.push_back(body.substr(start));
                break;
            }
            parts.push_back(body.substr(start, pos - start));
            start = pos + 1;
        }
        for (size_t i = 0; i + 1 < parts.size(); i += 2) {
            out[std::atoi(parts[i].c_str())] = parts[i + 1];
        }
        return out;
    }

    static std::optional<UserStats> parseStats(std::string const& body) {
        // Errors are "-1" etc.
        if (body.empty() || body.size() < 3 || body[0] == '-') return std::nullopt;
        auto kv = parseKeyValues(body);
        if (!kv.contains(1)) return std::nullopt;
        auto num = [&](int key) {
            auto it = kv.find(key);
            return it == kv.end() ? 0 : std::atoi(it->second.c_str());
        };
        UserStats s;
        s.stars = num(3);
        s.demons = num(4);
        s.moons = num(52);
        s.globalRank = num(30);
        return s;
    }

    std::optional<UserStats> cached(int accountID) {
        auto raw = cache::load(cacheKey(accountID));
        if (!raw) return std::nullopt;
        auto json = matjson::parse(*raw);
        if (json.isErr()) return std::nullopt;
        auto const& v = json.unwrap();
        UserStats s;
        s.stars = static_cast<int>(v["stars"].asInt().unwrapOr(0));
        s.demons = static_cast<int>(v["demons"].asInt().unwrapOr(0));
        s.moons = static_cast<int>(v["moons"].asInt().unwrapOr(0));
        s.globalRank = static_cast<int>(v["rank"].asInt().unwrapOr(0));
        return s;
    }

    bool needsRefresh(int accountID) {
        return accountID > 0 && cache::shouldRefresh(cacheKey(accountID));
    }

    void fetch(int accountID, std::function<void(bool)> done) {
        auto key = cacheKey(accountID);
        cache::markAttempt(key);

        // GD servers reject requests with a User-Agent; no userAgent is set, so none is sent.
        http::Request req;
        req.url = kUrl;
        req.post = true;
        req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
        req.timeoutSecs = 15;
        req.body = fmt::format(
            "secret={}&targetAccountID={}&gameVersion=22&binaryVersion=45&gdw=0", kSecret, accountID
        );

        // postSync runs on a worker thread; this callback runs on the main thread.
        http::send(std::move(req), [key, done = std::move(done)](web::WebResponse res) mutable {
            if (!res.ok()) return done(false);
            auto body = res.string().unwrapOr("");
            auto stats = parseStats(body);
            if (!stats) return done(false);

            auto json = matjson::Value::object();
            json["stars"] = stats->stars;
            json["demons"] = stats->demons;
            json["moons"] = stats->moons;
            json["rank"] = stats->globalRank;
            cache::store(key, json.dump(0));
            done(true);
        });
    }

    // ---- GD friends list (getGJUserList20.php, type 0 = friends) ------------------------------------------------------
    // The request needs the account's gjp2 (a credential): it is read from GJAccountManager::m_GJP2 right here, only put
    // into the form body of this one request to boomlings.com, and never logged, stored or sent anywhere else.
    static constexpr char const* kFriendsUrl = "http://www.boomlings.com/database/getGJUserList20.php";
    static constexpr size_t kMaxFriends = 1000;
    static constexpr int64_t kFriendsTtlSeconds = 3600;

    static std::string friendsKey(int accountID) {
        return fmt::format("gd-friends-{}", accountID);
    }

    std::optional<std::vector<int>> cachedFriends(int accountID, bool* fresh) {
        auto key = friendsKey(accountID);
        auto raw = cache::load(key);
        if (!raw) return std::nullopt;
        auto json = matjson::parse(*raw);
        if (json.isErr() || !json.unwrap().isArray()) return std::nullopt;
        std::vector<int> out;
        for (auto const& item : json.unwrap()) {
            int id = static_cast<int>(item.asInt().unwrapOr(0));
            if (id > 0) out.push_back(id);
        }
        if (fresh) *fresh = cache::age(key) < kFriendsTtlSeconds;
        return out;
    }

    void fetchFriends(int accountID, std::function<void(std::optional<std::vector<int>>)> cb) {
        auto acc = GJAccountManager::sharedState();
        if (!acc || accountID <= 0 || acc->m_accountID != accountID || acc->m_GJP2.empty()) return cb(std::nullopt);

        // Same request style as fetch(): form body, no User-Agent.
        http::Request req;
        req.url = kFriendsUrl;
        req.post = true;
        req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
        req.timeoutSecs = 15;
        req.body = fmt::format(
            "secret={}&accountID={}&gjp2={}&type=0&gameVersion=22&binaryVersion=45&gdw=0", kSecret, accountID,
            std::string(acc->m_GJP2)
        );
        http::send(std::move(req), [accountID, cb = std::move(cb)](web::WebResponse res) mutable {
            if (!res.ok()) return cb(std::nullopt);
            auto body = res.string().unwrapOr("");
            if (body.empty() || body[0] == '<' || (body[0] == '-' && body != "-2")) {
                return cb(std::nullopt); // -1 = error (e.g. bad gjp2), other negatives / HTML / empty = garbage
            }
            std::vector<int> ids;
            if (body != "-2") { // -2 = empty friends list (the only "no friends" answer)
                auto hash = body.find('#');
                if (hash != std::string::npos) body.resize(hash);
                size_t start = 0;
                while (start <= body.size() && ids.size() < kMaxFriends) {
                    auto bar = body.find('|', start);
                    auto entry = body.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
                    auto kv = parseKeyValues(entry);
                    auto it = kv.find(16); // 16 = account id
                    if (it != kv.end()) {
                        int id = std::atoi(it->second.c_str());
                        if (id > 0) ids.push_back(id);
                    }
                    if (bar == std::string::npos) break;
                    start = bar + 1;
                }
            }
            if (ids.empty() && body != "-2") return cb(std::nullopt); // unreadable answer, not an empty list
            auto arr = matjson::Value::array();
            for (int id : ids) arr.push(id);
            cache::store(friendsKey(accountID), arr.dump(0));
            cb(std::move(ids));
        });
    }
}
