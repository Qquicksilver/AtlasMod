#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The Atlas server (v0.11.0: contract v0.3, sessions). The address is a constant in AtlasServer.cpp; online features are
// always on.
//   POST   {base}/v1/session                   header X-Atlas-Token (Argon token) -> {session, accountId, username, expiresAt}
//   GET    {base}/v1/profile/{accountId}       optional X-Atlas-Session
//   GET    {base}/v1/profiles?ids=1,2,3        (max 100) optional X-Atlas-Session
//   PUT    {base}/v1/profile                   X-Atlas-Session; JSON {visibility, about, skills[8], hardest[<=3], publicHardest, friends[]}
//   DELETE {base}/v1/profile                   X-Atlas-Session
// All network goes through src/data/Http (detached std::thread + WebRequest sync call + queueInMainThread); callbacks
// run on the main thread and callers hold WeakRefs.
namespace atlas::server {
    constexpr int kSkillCount = 8;
    constexpr int kMaxHardest = 3;
    constexpr int64_t kProfileTtlSeconds = 600; // cached server profiles are reused for 10 minutes

    // ---- the logged-in GD account ----
    bool loggedIn();                 // GD account id > 0 and Argon says signed in
    int accountId();                 // 0 when not logged in
    std::string accountName();       // GD username ("" when not logged in)

    // ---- Atlas session (created with an Argon token, stored in the mod's saved values) ----
    bool verified();                 // a stored session exists, belongs to the current GD account and is not expired
    bool verifying();                // "Verify now" is running
    std::string verifyText();        // progress or error text of "Verify now" ("" = none)
    bool verifyIsError();
    void verifyNow();                // creates a session (Argon token -> POST /v1/session)

    // ---- profiles ----
    struct Profile {
        int accountId = 0;
        std::string username;
        std::string about;
        std::array<int, kSkillCount> skills = {}; // 0..100, order wave, ship, timings, memory, nerve, cps, flow, duals
        std::vector<int> hardest;                 // <= 3 level ids
        int publicHardest = 0;
        int64_t updatedAt = 0;                    // unix seconds, 0 = unknown
        std::string visibility = "public";        // "public" | "private" | "closed"
        bool limited = false;                     // true: only accountId / username / visibility / updatedAt are known
    };

    enum class Lookup { Found, NotFound, Unreachable };
    struct ProfileResult {
        Lookup status = Lookup::Unreachable;
        Profile profile;                          // valid when Found
    };

    // Cache key "srv-profile-<id>-v<viewer>" (Cache module), viewer = the logged-in account id while a valid session
    // exists, else 0 (so a copy fetched with a session never leaks to anonymous viewing). `fresh` = younger than
    // kProfileTtlSeconds.
    std::optional<ProfileResult> cachedProfile(int accountId, bool* fresh = nullptr);
    bool hasCachedProfile(int accountId);        // a Found entry exists (fresh or stale)

    // Cached copy when fresh, otherwise GET /v1/profile/{id} (with X-Atlas-Session when a valid session exists).
    // Simultaneous requests for one id share one request. On network trouble the result is Unreachable (a stale copy is
    // NOT substituted here; the caller can still read it with cachedProfile()).
    // explicitView = the player opened this profile on purpose: a limited PRIVATE answer while logged into GD without a
    // session creates a session (Argon) and fetches once more. Never pass true for batch loads.
    void fetchProfile(int accountId, std::function<void(ProfileResult)> cb, bool explicitView = false);
    // True when `r` is a limited private profile that a session could unlock (explicit viewing would upgrade it).
    bool needsSessionUpgrade(ProfileResult const& r);

    // GET /v1/profiles?ids=... for the ids that have no fresh cache entry (chunks of 100, one request at a time).
    // Ids the server does not return are cached as "not found". `cb(ok)` runs once at the end.
    void fetchProfiles(std::vector<int> ids, std::function<void(bool ok)> cb);

    // Looks up the name / tier of the hardest levels of a server profile that are neither on the Pointercrate list nor
    // known yet (GDDL search by id, one request at a time, at most 3). `onChange` runs after every stored result.
    void resolveLevels(std::vector<int> const& levelIDs, std::function<void()> onChange);

    // "just now", "5 min ago", "3 h ago", "2 days ago"; ts <= 0 -> "recently".
    std::string relativeTime(int64_t ts);

    // ---- publishing (own profile) ----
    // Skill web -> 0..100 ints: value = round(clamp(axis.value / skills::kTierMax, 0, 1) * 100) per axis in the order of
    // skills::kAxes (= wave, ship, timings, memory, nerve, cps, flow, duals); all 0 while the local web is locked.
    std::array<int, kSkillCount> localSkills();

    // Nothing is uploaded unless settings::publishConsent() is Yes (checked in one place, AtlasServer.cpp publishNow).
    void publish();                // explicit publish button: gives consent; local 11 s gap + server errors are reported as text
    void autoPublish();            // only with consent, "Auto-publish" on + a GD login, when the content changed, throttled
    void profileChanged();         // the own profile's data changed: autoPublish() a few seconds after the LAST call
    void visibilityChanged();      // after the visibility setting changed: autoPublish(), or a "saved, not published" hint
    void removeMine();             // DELETE /v1/profile, then turns auto-publish off

    bool busy();                   // a publish / delete request is out
    std::string statusText();      // last result in plain words ("" = nothing yet)
    bool statusIsError();

    // One listener (Settings page) told after every status / verification change. Replaces the previous one.
    void setListener(std::function<void()> fn);
}
