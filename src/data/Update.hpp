#pragma once

#include <functional>
#include <string>

// "Is there a newer Atlas?" One request to GitHub's latest-release endpoint, at most every 6 hours. Nothing is
// downloaded or installed: the only action is opening the fixed download page in the browser. Every failure is silent.
// The answer is cached, so available() works offline and turns false by itself after updating.
namespace atlas::update {
    enum class Status {
        Off,       // the setting is off
        Available, // a newer version is known
        Checking,  // a request is on its way
        UpToDate,  // the last check worked and found nothing newer
        Unknown,   // the last check failed (or there was none yet)
    };

    bool testBuild();            // compiled with ATLAS_TEST_UPDATE (see CMakeLists.txt)
    Status status();
    bool available();            // setting on and the cached release is newer than this build
    std::string currentText();   // the version that is compared, "v1.0.3"
    std::string latestText();    // cached release, "" = none
    std::string notes();         // its cleaned release notes, "" = none

    // Starts the request when the setting is on and the last attempt is 6 hours old. Main thread.
    void checkIfDue();
    // After the "Check for updates" switch changed.
    void settingChanged();
    // Runs on the main thread when the answer (or failure) arrived; replaces the previous listener.
    void setListener(std::function<void()> fn);

    void openDownloadPage();
    void openBugReportPage();
}
