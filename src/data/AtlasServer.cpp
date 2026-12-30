#include "AtlasServer.hpp"
#include "Cache.hpp"
#include "GDDL.hpp"
#include "GDServer.hpp"
#include "Http.hpp"
#include "Text.hpp"
#include "Pointercrate.hpp"
#include "ProfileService.hpp"
#include "Settings.hpp"
#include "../platform/ArgonAuth.hpp"
#include "Skills.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <thread>

using namespace geode::prelude;

namespace atlas::server {
    namespace {
        // The one place the server address lives.
        constexpr char const* kBaseUrl = "https://atlas-server.atlasgd.workers.dev";

        constexpr int64_t kChangeDebounceSeconds = 5;
        constexpr int64_t kMinPublishGapSeconds = 11; // the server allows one write per 10 s
        constexpr int64_t kAutoRetryAfterFailSeconds = 60;
        constexpr char const* kLastHashKey = "account/last-hash"; // Mod saved value (decimal string), see sendPublish

        // ---- in-memory state ------------------------------------------------------------------------------------
        bool g_busy = false;
        std::string g_status;
        bool g_statusError = false;
        int64_t g_lastSend = 0;     // unix seconds of the last PUT
        int64_t g_failUntil = 0;    // auto-publish stays quiet until then
        bool g_retryQueued = false;

        // session creation (shared by "Verify now", publishing and explicit profile viewing)
        bool g_sessionBusy = false;
        std::vector<std::function<void(bool, std::string)>> g_sessionWaiters;
        std::function<void(std::string)> g_sessionProgress;
        int64_t g_sessionFailUntil = 0; // no automatic session attempts (profile viewing) until then

        bool g_verifying = false;
        std::string g_verifyText;
        bool g_verifyError = false;

        std::function<void()> g_listener;

        std::map<std::string, std::vector<std::function<void(ProfileResult)>>> g_pending; // fetchProfile callbacks per key

        void notify() {
            auto fn = g_listener; // a listener may replace itself
            if (fn) fn();
        }

        void setStatus(std::string text, bool error) {
            g_status = std::move(text);
            g_statusError = error;
            notify();
        }

        // Runs `fn` on the main thread after `seconds` (a detached sleeping thread, same style as http::send).
        void later(int64_t seconds, std::function<void()> fn) {
            std::thread([seconds, fn = std::move(fn)]() mutable {
                std::this_thread::sleep_for(std::chrono::seconds(std::max<int64_t>(1, seconds)));
                geode::queueInMainThread([fn = std::move(fn)]() mutable { fn(); });
            }).detach();
        }

        http::Request makeRequest(std::string const& path) {
            http::Request req;
            req.url = std::string(kBaseUrl) + path;
            req.userAgent = "Atlas-GeodeMod";
            req.timeoutSecs = 15;
            req.expectJson = true; // every Atlas server answer is JSON (parsed only through Result-checked res.json())
            return req;
        }

        bool networkFailure(web::WebResponse const& res) {
            return res.code() < 100 || res.code() >= 600;
        }

        // The "error" code of a JSON error body ("" when there is none).
        std::string errorCode(web::WebResponse const& res) {
            auto json = res.json();
            if (json.isOk() && json.unwrap().isObject()) return json.unwrap()["error"].asString().unwrapOr("");
            return "";
        }

        bool isSessionExpired(web::WebResponse const& res) {
            return res.code() == 401 && errorCode(res) == "session_expired";
        }

        int currentAccount() {
            auto acc = GJAccountManager::sharedState();
            return acc && acc->m_accountID > 0 ? acc->m_accountID : 0;
        }

        // ---- JSON ---------------------------------------------------------------------------------------------------
        int64_t daysFromCivil(int y, int m, int d) { // days since 1970-01-01 (Howard Hinnant's algorithm)
            y -= m <= 2 ? 1 : 0;
            int64_t era = (y >= 0 ? y : y - 399) / 400;
            int64_t yoe = y - era * 400;
            int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
            int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
            return era * 146097 + doe - 719468;
        }

        // updatedAt: the contract does not say the type. Accepts unix seconds, unix milliseconds or an ISO 8601 string.
        int64_t parseTime(matjson::Value const& v) {
            if (v.isNumber()) {
                auto n = static_cast<int64_t>(v.asDouble().unwrapOr(0.0));
                return n > 100000000000LL ? n / 1000 : n;
            }
            if (v.isString()) {
                auto s = v.asString().unwrapOr("");
                int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0;
                if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &sec) >= 3 && y > 1970) {
                    return daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + sec;
                }
            }
            return 0;
        }

        bool parseProfile(matjson::Value const& v, Profile& out) {
            if (!v.isObject() || !v["accountId"].isNumber()) return false;
            out = Profile{};
            out.accountId = static_cast<int>(v["accountId"].asInt().unwrapOr(0));
            if (out.accountId <= 0) return false;
            out.username = text::sanitize(v["username"].asString().unwrapOr(""), false); // shown in labels: printable ASCII only
            out.about = text::sanitize(v["about"].asString().unwrapOr("")); // printable ASCII + '\n'
            auto const& sk = v["skills"];
            if (sk.isArray()) {
                int i = 0;
                for (auto const& item : sk) {
                    if (i >= kSkillCount) break;
                    out.skills[i++] = std::clamp(static_cast<int>(item.asInt().unwrapOr(0)), 0, 100);
                }
            }
            auto const& hd = v["hardest"];
            if (hd.isArray()) {
                for (auto const& item : hd) {
                    int id = static_cast<int>(item.asInt().unwrapOr(0));
                    if (id > 0 && static_cast<int>(out.hardest.size()) < kMaxHardest) out.hardest.push_back(id);
                }
            }
            out.publicHardest = static_cast<int>(v["publicHardest"].asInt().unwrapOr(0));
            out.updatedAt = parseTime(v["updatedAt"]);
            out.visibility = v["visibility"].asString().unwrapOr("public");
            if (out.visibility != "private" && out.visibility != "closed") out.visibility = "public";
            out.limited = v["limited"].asBool().unwrapOr(false);
            return true;
        }

        matjson::Value toJson(Profile const& p) {
            auto json = matjson::Value::object();
            json["accountId"] = p.accountId;
            json["username"] = p.username;
            json["about"] = p.about;
            auto sk = matjson::Value::array();
            for (int v : p.skills) sk.push(v);
            json["skills"] = sk;
            auto hd = matjson::Value::array();
            for (int id : p.hardest) hd.push(id);
            json["hardest"] = hd;
            json["publicHardest"] = p.publicHardest;
            json["updatedAt"] = p.updatedAt;
            json["visibility"] = p.visibility;
            json["limited"] = p.limited;
            return json;
        }

        // ---- the session -----------------------------------------------------------------------------------------------
        // A stored session is valid when it belongs to the CURRENT GD account and has not expired (30 s margin).
        std::string validSession() {
            auto token = settings::sessionToken();
            if (token.empty()) return "";
            int acc = currentAccount();
            if (acc <= 0 || settings::sessionAccount() != acc) return "";
            auto expires = settings::sessionExpires();
            if (expires > 0 && expires <= cache::now() + 30) return "";
            return token;
        }

        // The viewer id used in cache keys: the logged-in account while a valid session exists, else 0.
        int viewerId() {
            return validSession().empty() ? 0 : currentAccount();
        }

        // ---- profile cache (key "srv-profile-<id>-v<viewer>") ----------------------------------------------------------
        std::string profileKey(int id, int viewer) {
            return "srv-profile-" + std::to_string(id) + "-v" + std::to_string(viewer);
        }

        void storeFound(Profile const& p, int viewer) {
            auto json = matjson::Value::object();
            json["nf"] = 0;
            json["p"] = toJson(p);
            cache::store(profileKey(p.accountId, viewer), json.dump(0));
        }

        void storeNotFound(int id, int viewer) {
            auto json = matjson::Value::object();
            json["nf"] = 1;
            cache::store(profileKey(id, viewer), json.dump(0));
        }

        // ---- errors -------------------------------------------------------------------------------------------------
        // Plain words for a failed request. `retryAfter` is filled for 429.
        std::string errorText(web::WebResponse const& res, int64_t& retryAfter) {
            retryAfter = 0;
            if (networkFailure(res)) return "Can't reach the server.";
            std::string code, message;
            auto json = res.json();
            if (json.isOk() && json.unwrap().isObject()) {
                auto const& v = json.unwrap();
                code = v["error"].asString().unwrapOr("");
                message = text::sanitize(v["message"].asString().unwrapOr(""), false); // shown in the status line
                retryAfter = v["retryAfter"].asInt().unwrapOr(0);
            }
            switch (res.code()) {
                case 400:
                    return message.empty() ? "The server did not accept the profile data."
                                           : "The server did not accept the profile: " + message;
                case 401: return "Could not verify your GD account";
                case 403: return "The server refused the request.";
                case 429: {
                    if (retryAfter <= 0) retryAfter = 10;
                    return fmt::format("Wait {} s before publishing again.", retryAfter);
                }
                case 503:
                    return code == "auth_unavailable" ? "Account check is down, try again later"
                                                      : "The server is not available right now. Try again later.";
                default: return fmt::format("The server had a problem (error {}).", res.code());
            }
        }

        // ---- creating a session ---------------------------------------------------------------------------------------
        void finishSession(bool ok, std::string const& error) {
            g_sessionBusy = false;
            g_sessionProgress = nullptr;
            g_sessionFailUntil = ok ? 0 : cache::now() + kAutoRetryAfterFailSeconds;
            auto waiters = std::move(g_sessionWaiters);
            g_sessionWaiters.clear();
            for (auto& w : waiters) w(ok, error);
            notify();
        }

        // Argon token -> POST /v1/session. A 401 clears Argon's token and retries ONCE with a fresh one. The Argon token is
        // used for this request only (never stored); the returned session is Atlas' own token.
        void createSession(bool retried) {
            argonauth::getToken(
                [retried](bool ok, std::string tokenOrError) {
                    if (!ok) return finishSession(false, "Could not verify your GD account (" + tokenOrError + ")");
                    auto req = makeRequest("/v1/session");
                    req.post = true;
                    req.body = "{}";
                    req.headers.emplace_back("Content-Type", "application/json");
                    req.headers.emplace_back("X-Atlas-Token", tokenOrError);
                    http::send(std::move(req), [retried](web::WebResponse res) {
                        if (res.code() == 401 && !retried) {
                            argonauth::clearToken();
                            return createSession(true);
                        }
                        if (!res.ok()) {
                            int64_t retry = 0;
                            return finishSession(false, errorText(res, retry));
                        }
                        auto json = res.json();
                        if (json.isErr() || !json.unwrap().isObject()) {
                            return finishSession(false, "The server sent an answer Atlas could not read.");
                        }
                        auto const& v = json.unwrap();
                        auto session = v["session"].asString().unwrapOr("");
                        int account = static_cast<int>(v["accountId"].asInt().unwrapOr(0));
                        if (account <= 0) account = currentAccount();
                        if (session.empty()) return finishSession(false, "The server sent an answer Atlas could not read.");
                        if (account != currentAccount()) return finishSession(false, "Could not verify your GD account");
                        settings::setSession(session, account, parseTime(v["expiresAt"]));
                        finishSession(true, "");
                    });
                },
                [](std::string progress) {
                    if (g_sessionProgress) g_sessionProgress(progress);
                });
        }

        // Makes sure a valid session exists (creates one when needed), then calls `done(ok, errorText)` on the main thread
        // (synchronously when one exists already). Several callers share one creation.
        void ensureSession(std::function<void(std::string)> onProgress, std::function<void(bool, std::string)> done) {
            if (!loggedIn()) return done(false, "Log in to GD to use your online profile");
            if (!validSession().empty()) return done(true, "");
            settings::clearSession(); // stale: other account or expired
            g_sessionWaiters.push_back(std::move(done));
            if (g_sessionBusy) {
                if (onProgress && !g_sessionProgress) g_sessionProgress = std::move(onProgress);
                return;
            }
            g_sessionBusy = true;
            g_sessionProgress = std::move(onProgress);
            createSession(false);
        }

        // ---- publish payload ------------------------------------------------------------------------------------------
        struct Payload {
            std::string body;
            std::string hash; // decimal text
        };

        // Closed: only the visibility (the server clears the data). Public: the profile. Private: the profile + the
        // account ids of the player's GD friends.
        Payload buildPayload(int account, settings::Visibility vis, std::vector<int> const& friends) {
            auto json = matjson::Value::object();
            json["visibility"] = std::string(settings::visibilityName(vis));
            if (vis != settings::Visibility::Closed) {
                auto const snap = profile::build();
                json["about"] = text::limitAbout(Mod::get()->getSavedValue<std::string>("about-me", "")); // older saved text may hold characters the server now rejects
                auto sk = matjson::Value::array();
                for (int v : localSkills()) sk.push(v);
                json["skills"] = sk;
                auto hd = matjson::Value::array();
                for (auto const& card : snap.top) {
                    if (card.filled && card.levelID > 0) hd.push(card.levelID);
                }
                json["hardest"] = hd;
                json["publicHardest"] = 0; // later version
                if (vis == settings::Visibility::Private) {
                    auto fr = matjson::Value::array();
                    for (int id : friends) fr.push(id);
                    json["friends"] = fr;
                }
            }
            Payload p;
            p.body = json.dump(0);
            auto h = std::hash<std::string>{}(std::to_string(account) + "|" + p.body);
            p.hash = std::to_string(static_cast<unsigned long long>(h));
            return p;
        }

        void queueAutoRetry(int64_t seconds);

        // ---- one write request (PUT / DELETE) with the session -----------------------------------------------------------
        // ensureSession (Argon only when there is no valid session), then X-Atlas-Session. A 401 session_expired clears the
        // session and retries ONCE (new Argon token -> new session). `done` gets the final response (main thread); `fail`
        // gets a status text when no session could be created.
        struct WriteJob {
            std::string method;
            std::string path;
            std::string body; // empty = none
            bool retried = false;
            bool authing = false; // waiting for Argon (progress texts are only shown then)
            std::function<void(web::WebResponse)> done;
            std::function<void(std::string)> fail;
        };

        void runWrite(std::shared_ptr<WriteJob> job) {
            std::weak_ptr<WriteJob> weak = job;
            job->authing = validSession().empty();
            if (job->authing) setStatus("Verifying your GD account...", false);
            ensureSession(
                [weak](std::string progress) {
                    auto j = weak.lock();
                    if (j && j->authing) setStatus("Verifying your GD account... (" + progress + ")", false);
                },
                [job](bool ok, std::string error) {
                    job->authing = false;
                    if (!ok) return job->fail(error);
                    setStatus(job->method == "PUT" ? "Publishing..." : "Removing...", false);
                    auto req = makeRequest(job->path);
                    req.method = job->method;
                    if (!job->body.empty()) {
                        req.body = job->body;
                        req.headers.emplace_back("Content-Type", "application/json");
                    }
                    req.headers.emplace_back("X-Atlas-Session", validSession());
                    http::send(std::move(req), [job](web::WebResponse res) {
                        if (isSessionExpired(res) && !job->retried) {
                            job->retried = true;
                            settings::clearSession();
                            return runWrite(job);
                        }
                        job->done(std::move(res));
                    });
                });
        }

        // Friends for a private publish: fresh cache, else the GD server; when that fails the (stale) cached list, else
        // failure. cb(ok, ids).
        void resolveFriends(int account, bool manual, std::function<void(bool, std::vector<int>)> cb) {
            bool fresh = false;
            auto cached = gdserver::cachedFriends(account, &fresh);
            if (cached && fresh) return cb(true, std::move(*cached));
            if (manual) setStatus("Loading your GD friends...", false);
            gdserver::fetchFriends(account, [cached, cb = std::move(cb)](std::optional<std::vector<int>> fetched) mutable {
                if (fetched) return cb(true, std::move(*fetched));
                if (cached) return cb(true, std::move(*cached));
                cb(false, {});
            });
        }

        void sendPublish(bool manual, int account, settings::Visibility vis, std::vector<int> const& friends) {
            if (account != currentAccount()) { // the player switched GD accounts meanwhile
                g_busy = false;
                return;
            }
            auto payload = buildPayload(account, vis, friends);
            if (!manual && payload.hash == Mod::get()->getSavedValue<std::string>(kLastHashKey, "")) {
                g_busy = false; // nothing changed
                return;
            }
            auto job = std::make_shared<WriteJob>();
            job->method = "PUT";
            job->path = "/v1/profile";
            job->body = payload.body;
            g_lastSend = cache::now();

            auto hash = payload.hash;
            job->done = [hash](web::WebResponse res) {
                g_busy = false;
                g_lastSend = cache::now();
                if (res.ok()) {
                    Profile p;
                    auto json = res.json();
                    if (json.isOk() && parseProfile(json.unwrap(), p)) storeFound(p, viewerId());
                    Mod::get()->setSavedValue<std::string>(kLastHashKey, hash);
                    g_failUntil = 0;
                    setStatus("Profile published.", false);
                    return;
                }
                int64_t retry = 0;
                auto text = errorText(res, retry);
                g_failUntil = cache::now() + (retry > 0 ? retry : kAutoRetryAfterFailSeconds);
                setStatus(text, true);
            };
            job->fail = [](std::string text) {
                g_busy = false;
                g_failUntil = cache::now() + kAutoRetryAfterFailSeconds;
                setStatus(std::move(text), true);
            };
            runWrite(job);
        }

        // The actual publish. manual = the player pressed "Publish now" (errors are shown, throttle is reported as text).
        // THE CONSENT GATE: every PUT goes through here (publishNow -> sendPublish -> runWrite), so nothing about the
        // profile (and no friends request for it) is sent without account/publish-consent == yes.
        void publishNow(bool manual) {
            if (settings::publishConsent() != settings::Consent::Yes) return;
            if (!loggedIn()) {
                if (manual) setStatus("Log in to GD to use your online profile", true);
                return;
            }
            if (g_busy) return; // double presses while a publish / friends / Argon step is running are ignored
            int64_t wait = g_lastSend + kMinPublishGapSeconds - cache::now();
            if (wait > 0) {
                if (manual) setStatus(fmt::format("Wait {} s before publishing again.", wait), true);
                else queueAutoRetry(wait);
                return;
            }
            g_busy = true;
            int account = currentAccount();
            auto vis = settings::visibility();
            if (vis != settings::Visibility::Private) return sendPublish(manual, account, vis, {});

            resolveFriends(account, manual, [manual, account, vis](bool ok, std::vector<int> friends) {
                if (!ok) { // never publish "private" with a missing list; an empty list from the server is fine
                    g_busy = false;
                    g_failUntil = cache::now() + kAutoRetryAfterFailSeconds;
                    setStatus("Could not load your GD friends list", true);
                    return;
                }
                sendPublish(manual, account, vis, friends);
            });
        }

        void queueAutoRetry(int64_t seconds) {
            if (g_retryQueued) return;
            g_retryQueued = true;
            later(seconds + 1, [] {
                g_retryQueued = false;
                autoPublish();
            });
        }
    }

    // ---- the GD account ---------------------------------------------------------------------------------------------
    bool loggedIn() {
        return currentAccount() > 0 && argonauth::signedIn();
    }

    int accountId() {
        return loggedIn() ? currentAccount() : 0;
    }

    std::string accountName() {
        auto acc = GJAccountManager::sharedState();
        if (!acc || !loggedIn()) return "";
        return std::string(acc->m_username.c_str());
    }

    // ---- session / verification -------------------------------------------------------------------------------------
    bool verified() {
        return loggedIn() && !validSession().empty();
    }

    bool verifying() {
        return g_verifying;
    }

    std::string verifyText() {
        return g_verifyText;
    }

    bool verifyIsError() {
        return g_verifyError;
    }

    void verifyNow() {
        if (g_verifying) return;
        g_verifying = true;
        g_verifyError = false;
        g_verifyText = "Verifying your GD account...";
        notify();
        ensureSession(
            [](std::string progress) {
                if (!g_verifying) return;
                g_verifyText = "Verifying your GD account... (" + progress + ")";
                notify();
            },
            [](bool ok, std::string error) {
                g_verifying = false;
                g_verifyError = !ok;
                g_verifyText = ok ? "" : error;
                notify();
            });
    }

    // ---- reading profiles -------------------------------------------------------------------------------------------------
    std::optional<ProfileResult> cachedProfile(int accountId, bool* fresh) {
        auto key = profileKey(accountId, viewerId());
        auto raw = cache::load(key);
        if (!raw) return std::nullopt;
        auto json = matjson::parse(*raw);
        if (json.isErr() || !json.unwrap().isObject()) return std::nullopt;
        auto const& v = json.unwrap();
        if (fresh) *fresh = cache::age(key) < kProfileTtlSeconds;
        ProfileResult r;
        if (v["nf"].asInt().unwrapOr(0) != 0) {
            r.status = Lookup::NotFound;
            return r;
        }
        if (!parseProfile(v["p"], r.profile)) return std::nullopt;
        r.status = Lookup::Found;
        return r;
    }

    bool hasCachedProfile(int accountId) {
        auto r = cachedProfile(accountId);
        return r && r->status == Lookup::Found;
    }

    bool needsSessionUpgrade(ProfileResult const& r) {
        return r.status == Lookup::Found && r.profile.limited && r.profile.visibility == "private" && loggedIn() &&
               validSession().empty() && cache::now() >= g_sessionFailUntil;
    }

    namespace {
        // One GET /v1/profile/{id}, with X-Atlas-Session when a valid session exists. A 401 session_expired clears the
        // session and repeats the request ONCE anonymously. The result is cached under the viewer id that was used.
        void sendProfileGet(int accountId, bool allowSession, std::function<void(ProfileResult)> cb) {
            auto session = allowSession ? validSession() : std::string();
            int viewer = session.empty() ? 0 : currentAccount();
            auto req = makeRequest("/v1/profile/" + std::to_string(accountId));
            if (!session.empty()) req.headers.emplace_back("X-Atlas-Session", session);
            http::send(std::move(req), [accountId, viewer, usedSession = !session.empty(), cb = std::move(cb)](web::WebResponse res) mutable {
                if (usedSession && isSessionExpired(res)) {
                    settings::clearSession();
                    notify();
                    return sendProfileGet(accountId, false, std::move(cb));
                }
                ProfileResult result;
                if (res.ok()) {
                    auto json = res.json();
                    if (json.isOk() && parseProfile(json.unwrap(), result.profile)) {
                        result.status = Lookup::Found;
                        storeFound(result.profile, viewer);
                    }
                } else if (res.code() == 404) {
                    auto json = res.json();
                    if (json.isOk() && json.unwrap().isObject()) {
                        auto const& v = json.unwrap();
                        if (v["error"].asString().unwrapOr("") == "not_found") {
                            result.status = Lookup::NotFound;
                            storeNotFound(accountId, viewer);
                        }
                    }
                }
                cb(std::move(result));
            });
        }
    }

    void fetchProfile(int accountId, std::function<void(ProfileResult)> cb, bool explicitView) {
        if (accountId <= 0) {
            ProfileResult none;
            return cb(none); // Unreachable
        }
        bool fresh = false;
        auto cached = cachedProfile(accountId, &fresh);
        if (cached && fresh && !(explicitView && needsSessionUpgrade(*cached))) return cb(*cached);

        auto key = profileKey(accountId, viewerId()) + (explicitView ? "-e" : "");
        auto& waiting = g_pending[key];
        waiting.push_back(std::move(cb));
        if (waiting.size() > 1) return; // a request for this id is already out

        auto deliver = [key](ProfileResult result) {
            auto callbacks = std::move(g_pending[key]);
            g_pending.erase(key);
            for (auto& fn : callbacks) fn(result);
        };
        sendProfileGet(accountId, true, [accountId, explicitView, deliver](ProfileResult first) {
            // Opening a limited private profile on purpose: a session may show it in full (friends / the owner).
            if (!explicitView || !needsSessionUpgrade(first)) return deliver(std::move(first));
            ensureSession(nullptr, [accountId, first, deliver](bool ok, std::string) {
                if (!ok) return deliver(first);
                sendProfileGet(accountId, true, [first, deliver](ProfileResult second) {
                    deliver(second.status == Lookup::Unreachable ? first : std::move(second));
                });
            });
        });
    }

    namespace {
        struct BatchJob {
            std::vector<int> ids;
            size_t index = 0;
            std::string session; // empty = anonymous
            int viewer = 0;
            bool retried = false; // the current chunk was already repeated anonymously
            std::function<void(bool)> done;
        };

        void batchNext(std::shared_ptr<BatchJob> job) {
            if (job->index >= job->ids.size()) return job->done(true);
            size_t end = std::min(job->ids.size(), job->index + 100);
            std::vector<int> chunk(job->ids.begin() + static_cast<std::ptrdiff_t>(job->index),
                                   job->ids.begin() + static_cast<std::ptrdiff_t>(end));
            std::string list;
            for (size_t i = 0; i < chunk.size(); i++) list += (i ? "," : "") + std::to_string(chunk[i]);

            auto req = makeRequest("/v1/profiles");
            req.params.emplace_back("ids", list);
            if (!job->session.empty()) req.headers.emplace_back("X-Atlas-Session", job->session);
            http::send(std::move(req), [job, chunk, end](web::WebResponse res) {
                if (!job->session.empty() && !job->retried && isSessionExpired(res)) {
                    settings::clearSession(); // repeat this chunk anonymously
                    job->session.clear();
                    job->viewer = 0;
                    job->retried = true;
                    notify();
                    return batchNext(job);
                }
                if (!res.ok()) return job->done(false);
                auto json = res.json();
                if (json.isErr() || !json.unwrap().isObject()) return job->done(false);
                auto const& root = json.unwrap();
                if (!root["profiles"].isArray()) return job->done(false);
                std::set<int> seen;
                for (auto const& item : root["profiles"]) {
                    Profile p;
                    if (!parseProfile(item, p)) continue;
                    storeFound(p, job->viewer);
                    seen.insert(p.accountId);
                }
                for (int id : chunk) {
                    if (!seen.contains(id)) storeNotFound(id, job->viewer);
                }
                job->index = end;
                batchNext(job);
            });
        }
    }

    void fetchProfiles(std::vector<int> ids, std::function<void(bool ok)> cb) {
        auto job = std::make_shared<BatchJob>();
        std::set<int> unique;
        for (int id : ids) {
            if (id <= 0 || !unique.insert(id).second) continue;
            bool fresh = false;
            auto cached = cachedProfile(id, &fresh);
            if (cached && fresh) continue;
            job->ids.push_back(id);
        }
        job->session = validSession(); // batch loads never create a session
        job->viewer = job->session.empty() ? 0 : currentAccount();
        job->done = std::move(cb);
        batchNext(job);
    }

    // ---- hardest levels of another player ---------------------------------------------------------------------------------
    namespace {
        struct LevelJob {
            std::vector<int> ids;
            size_t index = 0;
            int failures = 0; // in a row
            std::function<void()> onChange;
        };

        void levelNext(std::shared_ptr<LevelJob> job) {
            if (job->index >= job->ids.size()) return;
            int id = job->ids[job->index++];
            gddl::SearchParams params;
            params.minID = id;
            params.maxID = id;
            params.limit = 10;
            gddl::searchLevels(params, [job, id](bool ok, std::vector<gddl::SearchHit> hits) {
                if (!ok) { // not remembered: tried again the next time the profile is opened
                    if (++job->failures < gddl::kMaxConsecutiveFailures) levelNext(job);
                    return;
                }
                job->failures = 0;
                std::string name;
                for (auto const& hit : hits) {
                    if (hit.id != id) continue;
                    name = hit.name;
                    if (hit.tier > 0) gddl::storeTier(id, hit.tier, hit.rating > 0.0 ? std::optional<double>(hit.rating) : std::nullopt);
                    break;
                }
                profile::rememberLevelName(id, name); // "" = looked up, nothing found (not asked again)
                if (job->onChange) job->onChange();
                levelNext(job);
            });
        }
    }

    void resolveLevels(std::vector<int> const& levelIDs, std::function<void()> onChange) {
        auto list = pointercrate::cachedList();
        auto job = std::make_shared<LevelJob>();
        for (int id : levelIDs) {
            if (id <= 3 || list.contains(id) || profile::levelNameKnown(id)) continue;
            job->ids.push_back(id);
        }
        if (job->ids.empty()) return;
        job->onChange = std::move(onChange);
        levelNext(job);
    }

    std::string relativeTime(int64_t ts) {
        if (ts <= 0) return "recently";
        int64_t d = cache::now() - ts;
        if (d < 60) return "just now";
        if (d < 3600) return fmt::format("{} min ago", d / 60);
        if (d < 86400) return fmt::format("{} h ago", d / 3600);
        int64_t days = d / 86400;
        return fmt::format("{} day{} ago", days, days == 1 ? "" : "s");
    }

    // ---- publishing ---------------------------------------------------------------------------------------------------------
    std::array<int, kSkillCount> localSkills() {
        std::array<int, kSkillCount> out = {};
        auto web = skills::compute();
        if (!web.unlocked) return out;
        for (int i = 0; i < kSkillCount; i++) {
            float t = std::clamp(web.axes[i].value / skills::kTierMax, 0.f, 1.f);
            out[i] = static_cast<int>(std::lround(t * 100.f));
        }
        return out;
    }

    // Only called from explicit "publish" buttons (Settings "Publish now", the first-launch popup): that IS consent.
    void publish() {
        if (loggedIn()) settings::setPublishConsent(true);
        publishNow(true);
    }

    void autoPublish() {
        if (!settings::autoPublish() || !loggedIn()) return;
        if (settings::publishConsent() != settings::Consent::Yes) return;
        if (g_busy) return queueAutoRetry(kMinPublishGapSeconds); // a publish is running: compare again afterwards
        if (cache::now() < g_failUntil) return;
        auto vis = settings::visibility();
        if (vis != settings::Visibility::Private) { // cheap pre-check; private compares after the friends list is known
            auto payload = buildPayload(currentAccount(), vis, {});
            if (payload.hash == Mod::get()->getSavedValue<std::string>(kLastHashKey, "")) return; // nothing changed
        }
        publishNow(false);
    }

    // Several changes in a row (Completions tab) become one upload. The timer also runs after Atlas is closed; a game
    // closed before it fires is caught up by the autoPublish() of the next profile page.
    void profileChanged() {
        static int generation = 0; // main thread only
        int mine = ++generation;
        later(kChangeDebounceSeconds, [mine] {
            if (mine == generation) autoPublish();
        });
    }

    void visibilityChanged() {
        if (!loggedIn()) return;
        g_failUntil = 0;
        if (settings::publishConsent() != settings::Consent::Yes) {
            return setStatus("Visibility saved, but not published.", false);
        }
        if (settings::autoPublish()) autoPublish();
        else setStatus("Visibility saved. Press Publish now to apply it.", false);
    }

    void removeMine() {
        if (!loggedIn()) return setStatus("Log in to GD to use your online profile", true);
        if (g_busy) return;

        auto job = std::make_shared<WriteJob>();
        job->method = "DELETE";
        job->path = "/v1/profile";
        g_busy = true;
        int account = currentAccount();
        job->done = [account](web::WebResponse res) {
            g_busy = false;
            if (res.ok() || res.code() == 404) {
                Mod::get()->setSavedValue<std::string>(kLastHashKey, "");
                storeNotFound(account, viewerId());
                g_failUntil = 0;
                settings::setAutoPublish(false); // otherwise the next auto-publish would upload it again
                return setStatus("Deleted. Auto-publish was turned off.", false);
            }
            int64_t retry = 0;
            auto text = errorText(res, retry);
            if (res.code() == 429) text = fmt::format("Wait {} s before trying again.", retry);
            setStatus(text, true);
        };
        job->fail = [](std::string text) {
            g_busy = false;
            setStatus(std::move(text), true);
        };
        runWrite(job);
    }

    bool busy() {
        return g_busy;
    }

    std::string statusText() {
        return g_status;
    }

    bool statusIsError() {
        return g_statusError;
    }

    void setListener(std::function<void()> fn) {
        g_listener = std::move(fn);
    }
}
