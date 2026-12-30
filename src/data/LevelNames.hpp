#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

// Names of levels GD's save no longer has a name for (GD drops level data). Asked from GD's servers in batches of 10
// (getGJLevels21.php type 10, only the level ids, no account data), one request at a time, at least 1 s apart.
// Names are kept for good in ONE saved value, "level-names" (JSON object id -> name); the older "lvl-name-<id>" cache
// keys are still read. Main thread only.
namespace atlas::levelnames {
    // The remembered name, "" = none.
    std::string remembered(int levelID);
    // Stores names (empty ones are skipped) with one write of the saved value.
    void remember(std::vector<std::pair<int, std::string>> const& names);

    bool asked(int levelID);   // GD answered for this level this session
    bool missing(int levelID); // ... and gave no name (not on GD any more, or a "-1" batch: asked again next session)
    int revision();            // changes when a name is stored or an answer arrives

    enum class Outcome { Answered, Failed };
    bool ready(); // no request on the wire and the last one is at least 1 s old
    // Sends one request for up to 10 of `levelIDs` that have no name and were not asked. false = nothing sent.
    bool fetch(std::vector<int> const& levelIDs, std::function<void(Outcome)> done);

    // For pages that show a few names (profile top 3, goals): one GD batch, then GDDL for what is still nameless.
    // `onChange` runs when something arrived.
    void resolve(std::vector<int> const& levelIDs, std::function<void()> onChange);
}
