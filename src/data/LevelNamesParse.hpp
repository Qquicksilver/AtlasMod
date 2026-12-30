#pragma once

#include "Text.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Request and answer of getGJLevels21.php for level names. std only, so it can be tested outside the game.
namespace atlas::levelnames::parse {
    constexpr size_t kBatch = 10; // the server answers with at most 10 levels per page

    // Form body of a "list of levels" search (type 10). No account data.
    inline std::string body(std::vector<int> const& ids) {
        std::string list;
        for (int id : ids) {
            if (!list.empty()) list += ',';
            list += std::to_string(id);
        }
        return "secret=Wmfd2893gb7&type=10&str=" + list + "&page=0&gameVersion=22&binaryVersion=45&gdw=0";
    }

    struct Answer {
        bool noneFound = false;           // the server said "-1": nothing found OR an error, so nothing is proven
        std::map<int, std::string> names; // level id -> name (printable ASCII)
    };

    // "levels#creators#songs#page#hash", levels split by '|', each "key:value:..." (1 = id, 2 = name).
    // nullopt = not an answer of the server (error page, rate limit, cut off).
    inline std::optional<Answer> answer(std::string_view raw) {
        auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
        while (!raw.empty() && space(raw.front())) raw.remove_prefix(1);
        while (!raw.empty() && space(raw.back())) raw.remove_suffix(1);

        Answer out;
        if (raw == "-1") {
            out.noneFound = true;
            return out;
        }
        if (raw.empty() || raw.front() == '<' || raw.front() == '-') return std::nullopt;
        auto hash = raw.find('#');
        if (hash == std::string_view::npos) return std::nullopt;

        auto levels = raw.substr(0, hash);
        bool any = !levels.empty();
        size_t start = 0;
        while (start < levels.size()) {
            auto bar = levels.find('|', start);
            if (bar == std::string_view::npos) bar = levels.size();
            auto level = levels.substr(start, bar - start);
            start = bar + 1;

            int id = 0;
            std::string name;
            size_t at = 0;
            while (at < level.size()) {
                auto keyEnd = level.find(':', at);
                if (keyEnd == std::string_view::npos) break;
                auto valueEnd = level.find(':', keyEnd + 1);
                if (valueEnd == std::string_view::npos) valueEnd = level.size();
                auto key = level.substr(at, keyEnd - at);
                auto value = level.substr(keyEnd + 1, valueEnd - keyEnd - 1);
                at = valueEnd + 1;
                if (key == "1" && !value.empty() && value.size() <= 9) {
                    int n = 0;
                    for (char c : value) {
                        if (c < '0' || c > '9') {
                            n = 0;
                            break;
                        }
                        n = n * 10 + (c - '0');
                    }
                    id = n;
                } else if (key == "2") {
                    name = text::sanitize(value.substr(0, 64), false);
                }
            }
            if (id > 0) out.names[id] = name;
        }
        if (any && out.names.empty()) return std::nullopt; // something else with a '#' in it
        return out;
    }
}
