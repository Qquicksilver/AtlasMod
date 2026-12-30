#pragma once

// "Swap all BGs with reactive" (settings::swapGdBackgrounds): GD's menus show Atlas' reactive background (black + pulse
// from the music playing) in place of their own.
namespace atlas::gdbg {
    // Call after the setting changed. The screens themselves change at the next scene switch.
    void refresh();
}
