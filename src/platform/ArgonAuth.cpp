// The ONLY file that includes Argon / arc. If the build crashes or fails here, it is the arc templates: replace this
// file. The header stays the same.
#include "ArgonAuth.hpp"

#include <Geode/Geode.hpp>
#include <dankmeme.argon/argon.hpp>

#include <memory>
#include <utility>

using namespace geode::prelude;

namespace atlas::argonauth {
    bool signedIn() {
        return argon::signedIn();
    }

    void clearToken() {
        argon::clearToken();
    }

    void getToken(std::function<void(bool, std::string)> done, std::function<void(std::string)> onProgress) {
        if (!argon::signedIn()) {
            if (done) done(false, "Log in to GD to use your online profile");
            return;
        }
        // The progress callback runs on Argon's worker thread: hop to the main thread.
        argon::AuthOptions options;
        if (onProgress) {
            options.progress = [onProgress](argon::AuthProgress p) {
                std::string text(argon::authProgressToString(p));
                geode::queueInMainThread([onProgress, text = std::move(text)] { onProgress(text); });
            };
        }
        // async::spawn runs the callback on the main thread (queueInMainThread, geode610 utils/async.hpp).
        async::spawn(argon::startAuth(std::move(options)), [done = std::move(done)](Result<std::string> result) {
            if (!done) return;
            if (result.isOk()) done(true, std::move(result).unwrap());
            else done(false, std::move(result).unwrapErr());
        });
    }
}
