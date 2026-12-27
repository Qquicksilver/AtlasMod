#pragma once

#include <string>
#include <vector>

// The Players tab's "Recent" list (Mod saved value "players-recent"): only GD name + account ID, newest first,
// one entry per account, at most kMax.
namespace atlas::recent {
    constexpr size_t kMax = 10;

    struct Entry {
        std::string name;
        int accountID = 0;
    };

    std::vector<Entry> load();
    void add(std::string const& name, int accountID); // moves an existing entry to the top
    void clear();
}
