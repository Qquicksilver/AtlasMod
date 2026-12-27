#pragma once

#include <Geode/Geode.hpp>

namespace atlas {
    // Pointercrate top-100 bracket of a rank, used for the Profile tab's particles + bottom glow colour.
    enum class RankBracket { None, First, Blue, Yellow, Green, Red };

    // 1 -> First, 2-5 -> Blue, 6-25 -> Yellow, 26-50 -> Green, 51-100 -> Red, anything else -> None.
    RankBracket bracketForRank(int rank);

    // Rising particles (AshField) + a full-height vertical glow (brightest at the bottom, black at the top) for ranked players. Both are as wide as
    // `size` (the caller passes the whole screen) and anchored at the bottom-left of this node (0, 0).
    class RankBackdrop : public cocos2d::CCNode {
    public:
        // Returns nullptr for RankBracket::None.
        static RankBackdrop* create(cocos2d::CCSize size, float unit, RankBracket bracket);

        // Glow covers the FULL screen height: alpha(u) = kGlowPeakAlpha * (1 - u)^kGlowExponent, u = 0 at the bottom, 1 at the top.
        static constexpr float kGlowPeakAlpha = 0.53f;  // alpha at the bottom edge (~RGB 136 white on black)
        static constexpr float kGlowExponent = 1.25f;   // near-linear fade, top ~15% almost black

    protected:
        bool init(cocos2d::CCSize size, float unit, RankBracket bracket);
        static cocos2d::CCTexture2D* makeGlowTexture(RankBracket bracket);
    };
}
