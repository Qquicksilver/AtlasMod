#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

// Text coming from outside the mod (Atlas server, Pointercrate, GDDL) is cut down to printable ASCII (0x20-0x7E) plus
// '\n' before it goes into a label. Everything else (control characters, UTF-8 / multi-byte sequences, '\r', '\t') is
// dropped, so GD's bitmap fonts never see a byte they cannot draw.
namespace atlas::text {
    inline bool allowedChar(unsigned char c) {
        return (c >= 0x20 && c <= 0x7E) || c == '\n';
    }

    // Single pass, one allocation. `keepNewlines` false = '\n' is dropped too (one-line labels).
    inline std::string sanitize(std::string_view in, bool keepNewlines = true) {
        std::string out;
        out.reserve(in.size());
        for (char ch : in) {
            auto c = static_cast<unsigned char>(ch);
            if (c == '\n' ? keepNewlines : allowedChar(c)) out.push_back(ch);
        }
        return out;
    }

    // The server's About Me rules: printable ASCII + '\n', at most 300 characters, at most 6 newlines.
    constexpr size_t kAboutMaxChars = 300;
    constexpr int kAboutMaxNewlines = 6;

    // Forces any text into those rules (extra newlines and everything past 300 characters are cut). Used before saving,
    // before filling the editor and before publishing.
    inline std::string limitAbout(std::string_view in) {
        std::string out;
        out.reserve(std::min(in.size(), kAboutMaxChars));
        int newlines = 0;
        for (char ch : in) {
            if (out.size() >= kAboutMaxChars) break;
            auto c = static_cast<unsigned char>(ch);
            if (c == '\n') {
                if (newlines >= kAboutMaxNewlines) continue;
                newlines++;
                out.push_back(ch);
            } else if (allowedChar(c)) {
                out.push_back(ch);
            }
        }
        return out;
    }
}
