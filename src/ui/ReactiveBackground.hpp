#pragma once

#include "../audio/MusicPulse.hpp"

#include <Geode/Geode.hpp>

namespace atlas {
    // Solid black behind the whole Atlas scene plus a dark-grey gradient from the top-right corner whose opacity follows
    // Geometry Dash's own audio pulse value (MusicPulse): louder / bassier music = brighter, fast rise and slow fall.
    // All instances share ONE MusicPulse (worker thread, metering state): an instance holds it while it is on screen, and
    // the last one to leave (onExit / destructor) shuts it down, so nothing stays on GD's audio engine. During a scene
    // transition two instances are alive; the analyser is still sampled only once per frame.
    // Added by AtlasLayer when th::reactive() is true, and by hooks/GDBackgrounds to GD's menus (gdMenu = true, follows
    // the "Swap all BGs with reactive" setting instead).
    class ReactiveBackground : public cocos2d::CCNode {
    public:
        static ReactiveBackground* create(cocos2d::CCSize size, bool gdMenu = false);
        ~ReactiveBackground() override;

        // GD pulse value -> 0..1 glow level: (pulse - kPulseLo) / (kPulseHi - kPulseLo), clamped. Quiet passages sit at
        // about 0.1 and loud music at 0.9..1.2; the two constants are guesses, never tuned on real music.
        static float levelForPulse(float pulse);
        static constexpr float kPulseLo = 0.15f;
        static constexpr float kPulseHi = 1.05f;
        static constexpr float kReleaseSeconds = 0.30f; // time constant of the slow fall

    protected:
        bool init(cocos2d::CCSize size);
        void update(float dt) override;
        void onEnter() override;
        void onExit() override;

        void hold(); // this instance uses the shared analyser (idempotent)
        void drop();

        void applyConfig();                                      // intensity -> gradient colour
        static cocos2d::CCTexture2D* makeGradientTexture(cocos2d::CCSize screen); // 256 x 256 RGBA, alpha stops of the mockup

        cocos2d::CCSprite* m_glow = nullptr;
        bool m_gdMenu = false;
        bool m_holding = false;
        float m_level = 0.f;      // current glow level 0..1
        int m_revision = -1;      // settings::revision() last applied
        GLubyte m_lastOpacity = 0;
    };
}
