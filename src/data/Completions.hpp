#pragma once

// Demons the player switched off on the Completions tab (hacked completions). A disabled demon counts nowhere in Atlas
// (profile::countedDemons). Only Atlas' own saved value changes, GD's save is never written.
//   Saved value "completions-disabled": JSON text, an array of level ids ("[123,456]"). Anything unreadable = empty.
namespace atlas::completions {
    bool isDisabled(int levelID);

    // Saves at once, bumps revision(), drops the POSSIBLE HARDEST snapshot and tells the publish path that the profile
    // changed (server::profileChanged, debounced). Nothing happens when the state is already that.
    void setDisabled(int levelID, bool disabled);

    int revision(); // changes with every setDisabled that changed something
}
