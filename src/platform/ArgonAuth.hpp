#pragma once
// GD-account sign-in through Argon v2 (separate Geode mod "dankmeme.argon").
// Deliberately plain: NO arc / argon / Geode async headers here. ALL Argon usage lives in ArgonAuth.cpp so that, if the
// compiler struggles with the arc templates, only that one file has to be replaced.
#include <functional>
#include <string>

namespace atlas::argonauth {
    // The player is logged into a GD account. Main thread only.
    bool signedIn();

    // Gets a fresh access token. Call it right before every request; do not store the token (Argon caches internally).
    // `done` is called on the MAIN thread exactly once: ok = true -> tokenOrError is the token, ok = false -> a
    // human-readable error. `onProgress` (optional) is called on the main thread with e.g. "Solving challenge".
    void getToken(std::function<void(bool ok, std::string tokenOrError)> done,
                  std::function<void(std::string progress)> onProgress = nullptr);

    // Forget the stored Argon token for this account (use after the server said 401).
    void clearToken();
}
