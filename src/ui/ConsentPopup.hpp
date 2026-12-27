#pragma once

#include <Geode/Geode.hpp>

namespace atlas {
    // "Publish your profile?" - asked the first time the own Atlas is opened while logged into GD, as long as
    // account/publish-consent is unset. "Publish" = yes (auto-publish on, publish now), "Not now" = no (auto-publish
    // off, never asked again). Closing it any other way (X / Esc) stores nothing and publishes nothing.
    class ConsentPopup : public geode::Popup {
    public:
        static ConsentPopup* create();

    protected:
        bool init();
        void onPublish(cocos2d::CCObject*);
        void onNotNow(cocos2d::CCObject*);
    };
}
