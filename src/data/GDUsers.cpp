#include "GDUsers.hpp"
#include "Cache.hpp"
#include "Http.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <map>
#include <thread>
#include <vector>

using namespace geode::prelude;

namespace atlas::gdusers {
    // Same secret / host / request style as GDServer.cpp (getGJUserInfo20): plain http, form body, no User-Agent.
    static constexpr char const* kSecret = "Wmfd2893gb7";
    static constexpr char const* kUrl = "http://www.boomlings.com/database/getGJUsers20.php";
    static constexpr char const* kInfoUrl = "http://www.boomlings.com/database/getGJUserInfo20.php";

    namespace {
        std::string asciiLower(std::string s) {
            for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            return s;
        }

        std::string trim(std::string const& s) {
            size_t a = 0, b = s.size();
            while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
            while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
            return s.substr(a, b - a);
        }

        // application/x-www-form-urlencoded value: unreserved characters stay, everything else (every byte of UTF-8
        // included) becomes %XX.
        std::string urlEncode(std::string const& s) {
            static constexpr char kHex[] = "0123456789ABCDEF";
            std::string out;
            for (unsigned char c : s) {
                bool plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
                             c == '_' || c == '.' || c == '~';
                if (plain) {
                    out.push_back(static_cast<char>(c));
                } else {
                    out.push_back('%');
                    out.push_back(kHex[c >> 4]);
                    out.push_back(kHex[c & 15]);
                }
            }
            return out;
        }

        // "1:name:2:123:..." -> {1: "name", 2: "123", ...} (same split as GDServer.cpp parseKeyValues)
        std::map<int, std::string> parseKeyValues(std::string const& body) {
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
            for (size_t i = 0; i + 1 < parts.size(); i += 2) out[std::atoi(parts[i].c_str())] = parts[i + 1];
            return out;
        }

        // Response: users separated by "|", then "#" + page info; "-1" = nothing found.
        Result parseResponse(std::string const& rawBody, std::string const& wantedLower) {
            Result r;
            auto body = trim(rawBody);
            if (body.empty()) return r; // Failed
            if (body == "-1") {
                r.status = Status::NotFound;
                return r;
            }
            // HTML / error text from a proxy or ban page: no key:value pairs at all -> Failed, not "not found"
            if (body[0] == '<' || body.find(':') == std::string::npos) return r;

            auto users = body.substr(0, body.find('#'));
            bool sawUser = false;
            size_t start = 0;
            while (start <= users.size()) {
                auto bar = users.find('|', start);
                auto chunk = users.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
                start = bar == std::string::npos ? users.size() + 1 : bar + 1;
                if (chunk.empty()) continue;
                auto kv = parseKeyValues(chunk);
                auto it = kv.find(1);
                if (it == kv.end()) continue;
                sawUser = true;
                if (asciiLower(trim(it->second)) != wantedLower) continue;
                auto player = profile::viewedFromServerKeys(kv);
                if (player.accountID <= 0) continue; // no account = no profile popup; treated as not found
                r.status = Status::Found;
                r.player = std::move(player);
                return r;
            }
            if (sawUser) r.status = Status::NotFound; // parsed users, none matched exactly
            return r;                                 // else unparsable -> Failed
        }

        // getGJUserInfo20: one user as "key:value" pairs; "-1" = no such account.
        Result parseAccountResponse(std::string const& rawBody, int accountID) {
            Result r;
            auto body = trim(rawBody);
            if (body == "-1") {
                r.status = Status::NotFound;
                return r;
            }
            if (body.empty() || body[0] == '<' || body[0] == '-' || body.find(':') == std::string::npos) return r; // Failed
            auto kv = parseKeyValues(body);
            if (!kv.contains(1)) return r;
            auto player = profile::viewedFromServerKeys(kv);
            if (player.accountID != accountID) return r;
            r.status = Status::Found;
            r.player = std::move(player);
            return r;
        }

        std::string encode(Result const& r) {
            auto o = matjson::Value::object();
            o["f"] = r.status == Status::Found ? 1 : 0;
            if (r.status == Status::Found) {
                auto const& p = r.player;
                o["u"] = p.username;
                o["uid"] = p.userID;
                o["aid"] = p.accountID;
                o["i"] = p.iconID;
                o["t"] = p.iconType;
                o["c1"] = p.color1;
                o["c2"] = p.color2;
                o["c3"] = p.glowColor;
                o["g"] = p.glow;
                o["s"] = p.stars;
                o["d"] = p.demons;
                o["m"] = p.moons;
                o["r"] = p.globalRank;
            }
            return o.dump(0);
        }

        std::optional<Result> decode(std::string const& raw) {
            auto json = matjson::parse(raw);
            if (json.isErr()) return std::nullopt;
            auto const& v = json.unwrap();
            auto geti = [&](char const* k) { return static_cast<int>(v[k].asInt().unwrapOr(0)); };
            Result r;
            if (geti("f") == 0) {
                r.status = Status::NotFound;
                return r;
            }
            auto& p = r.player;
            p.username = v["u"].asString().unwrapOr("");
            p.userID = geti("uid");
            p.accountID = geti("aid");
            p.iconID = std::max(1, geti("i"));
            p.iconType = geti("t");
            p.color1 = geti("c1");
            p.color2 = geti("c2");
            p.glowColor = geti("c3");
            p.glow = v["g"].asBool().unwrapOr(false);
            p.stars = geti("s");
            p.demons = geti("d");
            p.moons = geti("m");
            p.globalRank = geti("r");
            if (p.accountID <= 0) return std::nullopt;
            r.status = Status::Found;
            return r;
        }
    }

    std::string cacheKey(std::string const& name) {
        return "gd-user-" + asciiLower(trim(name));
    }

    std::optional<Result> cached(std::string const& name) {
        auto key = cacheKey(name);
        auto raw = cache::load(key);
        if (!raw) return std::nullopt;
        auto r = decode(*raw);
        if (!r) return std::nullopt;
        int64_t ttl = r->status == Status::Found ? kFoundTtlSeconds : kNotFoundTtlSeconds;
        if (cache::age(key) >= ttl) return std::nullopt;
        return r;
    }

    // ---- the one request queue (main thread only) ------------------------------------------------------------------
    namespace {
        struct Pending {
            std::string name;
            std::vector<std::function<void(Result)>> callbacks;
        };
        std::deque<Pending> g_queue;
        Pending g_current;              // valid while g_sending
        bool g_sending = false;
        bool g_waiting = false;         // the gap timer is running
        std::chrono::steady_clock::time_point g_lastDone; // epoch = no request yet

        void pump();

        void finish(Result const& r) {
            auto callbacks = std::move(g_current.callbacks);
            g_current = Pending();
            g_sending = false;
            g_lastDone = std::chrono::steady_clock::now();
            for (auto& cb : callbacks) cb(r); // a callback may queue the next lookup
            pump();
        }

        void pump() {
            if (g_sending || g_waiting || g_queue.empty()) return;

            auto const gap = std::chrono::milliseconds(kRequestGapMs);
            auto elapsed = std::chrono::steady_clock::now() - g_lastDone;
            if (elapsed < gap) {
                g_waiting = true;
                auto rest = std::chrono::duration_cast<std::chrono::milliseconds>(gap - elapsed) + std::chrono::milliseconds(1);
                std::thread([rest] {
                    std::this_thread::sleep_for(rest);
                    geode::queueInMainThread([] {
                        g_waiting = false;
                        pump();
                    });
                }).detach();
                return;
            }

            g_current = std::move(g_queue.front());
            g_queue.pop_front();
            g_sending = true;

            auto name = g_current.name;
            auto key = cacheKey(name);
            auto wanted = asciiLower(name);
            cache::markAttempt(key);

            // GD servers reject requests with a User-Agent; none is set (Http.cpp only sets it when asked to).
            int account = name.size() > 1 && name[0] == '#' ? std::atoi(name.c_str() + 1) : 0;

            http::Request req;
            req.url = account > 0 ? kInfoUrl : kUrl;
            req.post = true;
            req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
            req.timeoutSecs = 15;
            req.body = account > 0
                ? fmt::format("secret={}&targetAccountID={}&gameVersion=22&binaryVersion=45&gdw=0", kSecret, account)
                : fmt::format("secret={}&str={}&page=0&gameVersion=22&binaryVersion=45&gdw=0", kSecret, urlEncode(name));

            http::send(std::move(req), [key, wanted, account](web::WebResponse res) {
                Result r;
                if (res.ok()) {
                    auto body = res.string().unwrapOr("");
                    r = account > 0 ? parseAccountResponse(body, account) : parseResponse(body, wanted);
                }
                if (r.status != Status::Failed) cache::store(key, encode(r));
                finish(r);
            });
        }
    }

    void lookup(std::string const& rawName, std::function<void(Result)> cb, bool priority) {
        auto name = trim(rawName);
        if (name.empty()) {
            Result r;
            r.status = Status::NotFound;
            return cb(std::move(r));
        }
        if (auto hit = cached(name)) return cb(std::move(*hit));

        auto key = cacheKey(name);
        if (g_sending && cacheKey(g_current.name) == key) { // already on the wire: just listen
            g_current.callbacks.push_back(std::move(cb));
            return;
        }

        Pending entry;
        entry.name = name;
        auto it = std::find_if(g_queue.begin(), g_queue.end(), [&](Pending const& p) { return cacheKey(p.name) == key; });
        if (it != g_queue.end()) {
            entry = std::move(*it);
            g_queue.erase(it);
        }
        entry.callbacks.push_back(std::move(cb));
        if (priority) g_queue.push_front(std::move(entry));
        else g_queue.push_back(std::move(entry));
        pump();
    }
}
