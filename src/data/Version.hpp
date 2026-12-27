#pragma once

#include <algorithm>
#include <compare>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

// Version tags and release notes of the update check. std only, so it can be tested outside the game.
namespace atlas::version {
    struct Version {
        int major = 0;
        int minor = 0;
        int patch = 0;
        auto operator<=>(Version const&) const = default;
    };

    // Exactly MAJOR.MINOR.PATCH with an optional leading 'v'; 1 to 5 digits each, no suffix, no spaces.
    inline std::optional<Version> parse(std::string_view in) {
        if (!in.empty() && in.front() == 'v') in.remove_prefix(1);
        int parts[3] = {0, 0, 0};
        size_t i = 0;
        for (int p = 0; p < 3; p++) {
            if (p > 0) {
                if (i >= in.size() || in[i] != '.') return std::nullopt;
                i++;
            }
            int digits = 0;
            while (i < in.size() && in[i] >= '0' && in[i] <= '9') {
                if (++digits > 5) return std::nullopt;
                parts[p] = parts[p] * 10 + (in[i] - '0');
                i++;
            }
            if (digits == 0) return std::nullopt;
        }
        if (i != in.size()) return std::nullopt;
        return Version{parts[0], parts[1], parts[2]};
    }

    inline std::string toString(Version const& v) {
        return "v" + std::to_string(v.major) + "." + std::to_string(v.minor) + "." + std::to_string(v.patch);
    }

    constexpr size_t kNotesMaxChars = 400;
    constexpr size_t kNotesMaxLines = 8;
    constexpr size_t kNotesLineWidth = 54;

    // Release notes for a small popup: heading marks, ** and ` removed, blank lines collapsed, word-wrapped, at most
    // kNotesMaxLines lines and about kNotesMaxChars characters ("..." when something was cut). The input must already
    // be printable ASCII + '\n' (text::sanitize).
    inline std::string cleanNotes(std::string_view in) {
        std::string out;
        size_t lines = 0;
        bool blankPending = false;
        bool cut = false;

        // false = no room left
        auto emit = [&](std::string_view line) {
            size_t need = blankPending ? 2 : 1;
            if (lines + need > kNotesMaxLines || out.size() + need + line.size() > kNotesMaxChars) return false;
            if (lines > 0) out += blankPending ? "\n\n" : "\n";
            out += line;
            lines += lines > 0 ? need : 1;
            blankPending = false;
            return true;
        };

        size_t pos = 0;
        while (pos < in.size() && !cut) {
            size_t end = in.find('\n', pos);
            if (end == std::string_view::npos) end = in.size();
            auto raw = in.substr(pos, end - pos);
            pos = end + 1;

            std::string line;
            for (size_t i = 0; i < raw.size(); i++) {
                if (raw[i] == '`') continue;
                if (raw[i] == '*' && i + 1 < raw.size() && raw[i + 1] == '*') {
                    i++;
                    continue;
                }
                line.push_back(raw[i]);
            }
            size_t start = line.find_first_not_of(' ');
            if (start != std::string::npos && line[start] == '#') {
                // markdown heading: "## Title" -> "Title" ("#1 ..." stays)
                size_t after = line.find_first_not_of('#', start);
                if (after == std::string::npos) start = std::string::npos;
                else if (line[after] == ' ') start = line.find_first_not_of(' ', after);
            }
            if (start == std::string::npos) {
                blankPending = lines > 0;
                continue;
            }
            line.erase(0, start);
            line.erase(line.find_last_not_of(' ') + 1);

            std::string_view rest = line;
            while (!rest.empty()) {
                size_t take = rest.size();
                if (take > kNotesLineWidth) {
                    size_t space = rest.rfind(' ', kNotesLineWidth);
                    take = (space == std::string_view::npos || space == 0) ? kNotesLineWidth : space;
                }
                auto piece = rest.substr(0, take);
                while (!piece.empty() && piece.back() == ' ') piece.remove_suffix(1);
                if (!emit(piece)) {
                    cut = true;
                    break;
                }
                rest.remove_prefix(take);
                while (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
            }
        }

        if (cut && !out.empty()) {
            // make room on the last line for the dots
            size_t lineStart = out.rfind('\n');
            lineStart = lineStart == std::string::npos ? 0 : lineStart + 1;
            size_t keep = std::min(out.size() - lineStart, kNotesLineWidth - 3);
            out.erase(lineStart + keep);
            out += "...";
        }
        return out;
    }
}
