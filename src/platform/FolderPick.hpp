#pragma once
// Native Windows folder picker. Deliberately free of Geode / cocos headers (same idea as Mythril Recorder's FilePick.cpp):
// <windows.h> and Geode's headers do not mix well.

#include <optional>
#include <string>

namespace atlas::platform {
    // Shows the system "select folder" dialog (IFileOpenDialog + FOS_PICKFOLDERS), starting in `startDirUtf8` when it
    // exists. Returns the chosen folder as UTF-8, or nullopt when cancelled / on failure. Blocks until closed.
    std::optional<std::string> pickFolder(std::string const& startDirUtf8);
}
