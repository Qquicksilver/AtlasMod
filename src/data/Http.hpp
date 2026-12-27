#pragma once

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace atlas::http {
    constexpr size_t kDefaultMaxBytes = 2 * 1024 * 1024; // 2 MB

    // Plain description of one request. It is turned into a web::WebRequest on the worker thread.
    struct Request {
        std::string url;
        bool post = false;
        // Explicit HTTP method ("PUT", "DELETE", ...). Empty = GET, or POST when `post` is set.
        // Sent with web::WebRequest::sendSync(method, url, mod) (geode610 web.hpp:267).
        std::string method;
        // No value = no User-Agent header at all (web::WebRequest's default). RobTop's servers need that.
        std::optional<std::string> userAgent;
        std::vector<std::pair<std::string, std::string>> headers;
        std::vector<std::pair<std::string, std::string>> params; // query parameters
        std::string body;                                        // raw body (POST / PUT; set a Content-Type header yourself)
        int timeoutSecs = 15;
        // Largest response body accepted. A bigger one is treated as a network failure (see send()).
        size_t maxBytes = kDefaultMaxBytes;
        // Set by callers that parse JSON: a SUCCESSFUL (2xx) response whose Content-Type does not contain "json"
        // (case-insensitive) and has a body is treated as a network failure. Error statuses are passed through (404 / 401 / 429 ... are
        // still told apart by their code). Leave false for RobTop's plain-text answers.
        bool expectJson = false;
    };

    // A rejected response (too big, wrong Content-Type) reaches `cb` as a default-constructed web::WebResponse: code() == 0,
    // so ok() is false and the body is empty (web.hpp:173, web.cpp:330; callers already treat code < 100 as a network
    // failure). Geode 6.1 has no max-size option and its write / progress callbacks never abort a transfer
    // (web.cpp:543-559, 843-872), so the size is checked once the body has arrived, without copying it (`data()` const&).
    //
    // Sends the request on a detached worker thread with the blocking getSync / postSync / sendSync (no arc / coroutine
    // templates are instantiated here), then calls `cb` on the main thread with the response.
    // The worker touches no shared state. Same pattern as Mythril Recorder's MacroBrowser getAsync.
    void send(Request req, std::function<void(geode::utils::web::WebResponse)> cb);
}
