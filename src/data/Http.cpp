#include "Http.hpp"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <thread>

using namespace geode::prelude;

namespace atlas::http {
    namespace {
        bool iequals(std::string_view a, std::string_view b) {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); i++) {
                if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
            }
            return true;
        }

        // Response header lookup that ignores the case of the NAME (WebResponse::header is an exact-case map lookup,
        // web.cpp:382, and HTTP/2 servers send lower-case names).
        std::string headerValue(web::WebResponse const& res, std::string_view name) {
            for (auto const& key : res.headers()) {
                if (!iequals(key, name)) continue;
                if (auto v = res.header(key)) return std::string(std::string_view(*v));
            }
            return {};
        }

        bool isJsonType(web::WebResponse const& res) {
            auto type = headerValue(res, "content-type");
            std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return type.find("json") != std::string::npos;
        }

        // Applies the limits. Returns false when the response must be dropped.
        bool acceptable(Request const& req, web::WebResponse const& res) {
            if (res.data().size() > req.maxBytes) return false; // const& overload: no copy of the body
            if (req.expectJson && res.ok() && !res.data().empty() && !isJsonType(res)) return false; // empty 2xx (204): nothing to parse
            return true;
        }
    }

    void send(Request req, std::function<void(web::WebResponse)> cb) {
        Mod* mod = Mod::get();
        std::thread([mod, req = std::move(req), cb = std::move(cb)]() mutable {
            web::WebRequest wr;
            if (req.userAgent) wr.userAgent(*req.userAgent);
            wr.timeout(asp::Duration::fromMillis(static_cast<uint64_t>(std::max(0, req.timeoutSecs)) * 1000));
            for (auto const& [name, value] : req.headers) wr.header(name, value);
            for (auto const& [name, value] : req.params) wr.param(name, value);
            if (!req.body.empty()) wr.bodyString(req.body);

            web::WebResponse res;
            if (!req.method.empty()) res = wr.sendSync(req.method, req.url, mod); // PUT / DELETE / ...
            else if (req.post) res = wr.postSync(req.url, mod);
            else res = wr.getSync(req.url, mod);
            if (!acceptable(req, res)) {
                geode::log::warn("Atlas: dropped a response (too large or wrong content type, code {})", res.code());
                res = web::WebResponse(); // code 0: ok() false, empty body
            }
            geode::queueInMainThread([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }).detach();
    }
}
