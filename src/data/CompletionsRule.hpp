#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

// The plain logic of the Completions tab. std only, so it can be tested outside the game.
namespace atlas::completions::rule {
    enum class Sort : int { Abc = 0, Difficulty = 1 };

    // What the order of a row depends on. `key` is profile::rankKey (lower = harder).
    struct SortItem {
        std::string name;
        std::tuple<int, double, int> key;
        int levelID = 0;
        bool disabled = false;
    };

    inline std::string asciiLower(std::string s) {
        for (auto& c : s) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        return s;
    }

    // Disabled demons always go to the bottom; inside both groups the same order applies.
    inline bool before(SortItem const& a, SortItem const& b, Sort sort) {
        if (a.disabled != b.disabled) return b.disabled;
        if (sort == Sort::Difficulty && a.key != b.key) return a.key < b.key;
        auto an = asciiLower(a.name), bn = asciiLower(b.name);
        if (an.empty() != bn.empty()) return bn.empty(); // still without a name: after the named ones
        if (an != bn) return an < bn;
        return a.levelID < b.levelID;
    }

    // "12 demons beaten - 10 counted - 2 disabled" (the last part only when something is disabled).
    inline std::string subtitle(int total, int disabled) {
        std::string out = std::to_string(total) + (total == 1 ? " demon beaten - " : " demons beaten - ");
        out += std::to_string(total - disabled) + " counted";
        if (disabled > 0) out += " - " + std::to_string(disabled) + " disabled";
        return out;
    }

    // Search: the query is part of the name (ignoring case) or the start of the level id. Both arguments lower case
    // (`query` through searchKey); an empty query matches everything.
    inline std::string searchKey(std::string const& typed) {
        auto first = typed.find_first_not_of(' ');
        if (first == std::string::npos) return "";
        auto last = typed.find_last_not_of(' ');
        return asciiLower(typed.substr(first, last - first + 1));
    }

    inline bool matches(std::string const& lowerName, int levelID, std::string const& query) {
        if (query.empty()) return true;
        if (lowerName.find(query) != std::string::npos) return true;
        return std::to_string(levelID).starts_with(query);
    }

    inline std::string matchText(size_t count) {
        return std::to_string(count) + (count == 1 ? " match" : " matches");
    }

    // 12345 -> "12,345"
    inline std::string thousands(long long value) {
        bool negative = value < 0;
        std::string digits = std::to_string(negative ? -value : value);
        std::string out;
        for (size_t i = 0; i < digits.size(); i++) {
            if (i > 0 && (digits.size() - i) % 3 == 0) out.push_back(',');
            out.push_back(digits[i]);
        }
        return negative ? "-" + out : out;
    }

    // Rows [first, last) of a list that can be seen: `viewTop` = distance from the top of the content to the top edge of
    // the view, `rowsTop` = where the first row starts, `extra` = rows kept ready above and below.
    struct Range {
        size_t first = 0;
        size_t last = 0;
    };
    inline Range visibleRows(float viewTop, float viewHeight, float rowsTop, float stride, size_t count, size_t extra) {
        Range r;
        if (count == 0 || stride <= 0.f) return r;
        float from = (viewTop - rowsTop) / stride;
        float to = (viewTop + viewHeight - rowsTop) / stride;
        long long first = static_cast<long long>(std::max(0.f, from)) - static_cast<long long>(extra);
        long long last = static_cast<long long>(std::max(0.f, to)) + 1 + static_cast<long long>(extra);
        r.first = static_cast<size_t>(std::clamp<long long>(first, 0, static_cast<long long>(count)));
        r.last = static_cast<size_t>(std::clamp<long long>(last, 0, static_cast<long long>(count)));
        return r;
    }
}
