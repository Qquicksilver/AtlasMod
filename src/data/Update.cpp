#include "Update.hpp"
#include "Cache.hpp"
#include "Http.hpp"
#include "Settings.hpp"
#include "UpdateParse.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>

using namespace geode::prelude;

namespace atlas::update {
    namespace {
        // Fixed addresses. Nothing the server sends is ever opened.
        constexpr char const* kApiUrl = "https://api.github.com/repos/Qquicksilver/AtlasMod/releases/latest";
        constexpr char const* kDownloadUrl = "https://github.com/Qquicksilver/AtlasMod/releases/latest";
        constexpr char const* kBugReportUrl = "https://github.com/Qquicksilver/AtlasMod/issues/new";

        constexpr char const* kCacheKey = "update-latest";    // "<tag>\n<notes>"
        constexpr char const* kAttemptKey = "update-attempt"; // unix seconds, saved so failures don't repeat every launch
        constexpr int64_t kWaitSeconds = 6 * 3600;

        bool g_inFlight = false;

        std::function<void()>& listener() {
            static std::function<void()> fn;
            return fn;
        }

        void notify() {
            if (listener()) listener()();
        }

        version::Version current() {
#ifdef ATLAS_TEST_UPDATE
            return {0, 0, 1};
#else
            auto v = Mod::get()->getVersion();
            return {static_cast<int>(v.getMajor()), static_cast<int>(v.getMinor()), static_cast<int>(v.getPatch())};
#endif
        }

        std::optional<parse::Release> cached() {
            auto payload = cache::load(kCacheKey);
            if (!payload) return std::nullopt;
            auto split = payload->find('\n');
            auto tag = version::parse(std::string_view(*payload).substr(0, split));
            if (!tag) return std::nullopt;
            std::string notes;
            if (split != std::string::npos) notes = text::sanitize(std::string_view(*payload).substr(split + 1));
            return parse::Release{*tag, std::move(notes)};
        }
    }

    bool testBuild() {
#ifdef ATLAS_TEST_UPDATE
        return true;
#else
        return false;
#endif
    }

    bool available() {
        if (!settings::checkUpdates()) return false;
        auto release = cached();
        return release && release->version > current();
    }

    Status status() {
        if (!settings::checkUpdates()) return Status::Off;
        if (available()) return Status::Available;
        if (g_inFlight) return Status::Checking;
        if (!cached()) return Status::Unknown;
        // The last attempt worked when the cache was written at or after it.
        int64_t attempt = Mod::get()->getSavedValue<int64_t>(kAttemptKey, 0);
        return cache::now() - cache::age(kCacheKey) >= attempt ? Status::UpToDate : Status::Unknown;
    }

    std::string currentText() {
        return version::toString(current());
    }

    std::string latestText() {
        auto release = cached();
        return release ? version::toString(release->version) : std::string();
    }

    std::string notes() {
        auto release = cached();
        return release ? release->notes : std::string();
    }

    void checkIfDue() {
        if (!settings::checkUpdates() || g_inFlight) return;
        int64_t now = cache::now();
        int64_t attempt = Mod::get()->getSavedValue<int64_t>(kAttemptKey, 0);
        // an attempt "in the future" means the clock was changed: check again
        if (!testBuild() && attempt > 0 && now >= attempt && now - attempt < kWaitSeconds) return;
        Mod::get()->setSavedValue<int64_t>(kAttemptKey, now);
        g_inFlight = true;

        http::Request req;
        req.url = kApiUrl;
        req.userAgent = "Atlas-GeodeMod";
        req.headers = {{"Accept", "application/vnd.github+json"}};
        req.expectJson = true;
        req.maxBytes = 256 * 1024;
        req.timeoutSecs = 10;
        http::send(std::move(req), [](web::WebResponse res) {
            g_inFlight = false;
            if (res.ok()) {
                auto json = res.json();
                if (json.isOk()) {
                    auto root = std::move(json).unwrap();
                    if (auto release = parse::release(root)) {
                        cache::store(kCacheKey, version::toString(release->version) + "\n" + release->notes);
                    }
                }
            }
            notify();
        });
    }

    void settingChanged() {
        checkIfDue();
        notify();
    }

    void setListener(std::function<void()> fn) {
        listener() = std::move(fn);
    }

    void openDownloadPage() {
        web::openLinkInBrowser(kDownloadUrl);
    }

    void openBugReportPage() {
        web::openLinkInBrowser(kBugReportUrl);
    }
}
