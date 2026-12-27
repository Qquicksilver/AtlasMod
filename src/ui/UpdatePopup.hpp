#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>

namespace atlas {
    // "Update available": the two versions, the release notes and a button that opens the download page.
    class UpdatePopup : public geode::Popup {
    public:
        static UpdatePopup* create();

    protected:
        bool init();
        void onLater(cocos2d::CCObject*);
        void onDownload(cocos2d::CCObject*);
    };
}
