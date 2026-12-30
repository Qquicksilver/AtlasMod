#pragma once

#include <string>
#include <vector>

// Which GD account a Pointercrate player is. std only, so it can be tested outside the game.
//
// Without an entry here, a top-100 player is matched by name only, so anybody who takes that GD name is shown with that
// rank. An entry ties the Pointercrate player to ONE GD account: only that account gets the rank, under any GD name.
//
// HOW TO FILL IT (one line per player, both numbers must be checked by hand):
//   - pointercrate player id: the "id" field of https://pointercrate.com/api/v1/players/ranking/?limit=100
//   - GD account id: the number of that player's GD account (NOT the user id / player id). The Atlas server and GD's
//     account URLs use this number.
//   Example line:   {1234, 5678901},
namespace atlas::accounts {
    struct Known {
        int pointercrateID = 0;
        int accountID = 0;
    };

    // EMPTY ON PURPOSE.
    inline std::vector<Known> const kKnownAccounts = {
    };

    inline int accountFor(std::vector<Known> const& table, int pointercrateID) {
        for (auto const& k : table) {
            if (k.pointercrateID == pointercrateID && k.accountID > 0) return k.accountID;
        }
        return 0;
    }

    // Best (lowest) rank 1..100 of a GD player in the top 100, 0 = none. `Entry` has `rank` and `id`; `nameMatches(e)`
    // says whether the entry's Pointercrate name is the player's GD name. A player who is in the table counts only by id;
    // entries that belong to another account are never matched by name.
    template <class Entries, class NameMatches>
    int bestRank(Entries const& entries, std::vector<Known> const& table, int accountID, NameMatches nameMatches) {
        bool listed = false;
        for (auto const& k : table) listed = listed || (accountID > 0 && k.accountID == accountID);

        int best = 0;
        for (auto const& e : entries) {
            if (e.rank < 1 || e.rank > 100) continue;
            int owner = accountFor(table, e.id);
            bool match = listed ? owner == accountID : owner == 0 && nameMatches(e);
            if (match && (best == 0 || e.rank < best)) best = e.rank;
        }
        return best;
    }
}
