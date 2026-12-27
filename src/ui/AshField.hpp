#pragma once

#include <Geode/Geode.hpp>
#include <vector>

namespace atlas {
    // Cheap "rising ash" effect: ~48 dots redrawn into one CCDrawNode at 30 fps.
    // Dots drift upward and slightly to the LEFT, and fade in/out.
    class AshField : public cocos2d::CCNode {
    public:
        // `rainbow` cycles the hue per particle (used for the Chromatic tier).
        static AshField* create(cocos2d::CCSize size, float unit, cocos2d::ccColor3B tint, bool rainbow);
        // Two-colour mode (rank #1): each dot keeps ONE colour for its whole life: `b` with probability `bChance`,
        // otherwise `a` (no blending between the two).
        static AshField* createTwoColor(cocos2d::CCSize size, float unit, cocos2d::ccColor3B a, cocos2d::ccColor3B b,
                                        float bChance = 1.f / 3.f);

    protected:
        struct Dot {
            float x, y;
            float speedY, speedX;
            float radius;
            float phase;
            float life;    // 0..1 progress, wraps
            float lifeRate;
            float hue;
            bool useB; // two-colour mode: this dot uses tint2
        };

        bool init(cocos2d::CCSize size, float unit, cocos2d::ccColor3B tint, bool rainbow);
        void respawn(Dot& d, bool anywhere);
        void step(float dt);

        cocos2d::CCDrawNode* m_draw = nullptr;
        cocos2d::CCSize m_size;
        float m_unit = 1.f;
        cocos2d::ccColor3B m_tint;
        bool m_rainbow = false;
        bool m_twoColor = false;
        cocos2d::ccColor3B m_tint2 = {255, 255, 255};
        float m_bChance = 0.f;
        float m_time = 0.f;
        std::vector<Dot> m_dots;
    };
}
