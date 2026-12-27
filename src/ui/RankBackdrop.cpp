#include "RankBackdrop.hpp"
#include "AshField.hpp"
#include "Theme.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    namespace {
        constexpr int kTexW = 8;
        constexpr int kTexH = 512;

        ccColor3B bracketColor(RankBracket b) {
            auto const& p = th::pal();
            switch (b) {
                case RankBracket::First: return p.rankGold; // particles only; the glow of #1 is plain white
                case RankBracket::Blue: return p.rankBlue;
                case RankBracket::Yellow: return p.rankYellow;
                case RankBracket::Green: return p.rankGreen;
                case RankBracket::Red: return p.rankRed;
                default: return p.ashNone;
            }
        }
    }

    RankBracket bracketForRank(int rank) {
        if (rank == 1) return RankBracket::First;
        if (rank >= 2 && rank <= 5) return RankBracket::Blue;
        if (rank >= 6 && rank <= 25) return RankBracket::Yellow;
        if (rank >= 26 && rank <= 50) return RankBracket::Green;
        if (rank >= 51 && rank <= 100) return RankBracket::Red;
        return RankBracket::None;
    }

    // Straight-alpha RGBA texture covering the whole screen height: the bottom row is the strongest, the top row ~0.
    // u = distance from the bottom edge (0..1); alpha = peak * (1 - u)^1.25. Rank #1 uses plain white (rankWhite).
    // (The first row of the pixel buffer is the TOP row, as in ReactiveBackground.)
    CCTexture2D* RankBackdrop::makeGlowTexture(RankBracket bracket) {
        std::vector<unsigned char> px(static_cast<size_t>(kTexW) * kTexH * 4);
        auto base = bracket == RankBracket::First ? th::pal().rankWhite : bracketColor(bracket);
        float r = base.r, g = base.g, b = base.b;
        for (int y = 0; y < kTexH; y++) {
            float u = 1.f - (static_cast<float>(y) + 0.5f) / kTexH;
            float a = kGlowPeakAlpha * std::pow(std::clamp(1.f - u, 0.f, 1.f), kGlowExponent);
            for (int x = 0; x < kTexW; x++) {
                auto* p = &px[(static_cast<size_t>(y) * kTexW + x) * 4];
                p[0] = static_cast<unsigned char>(std::lround(std::clamp(r, 0.f, 255.f)));
                p[1] = static_cast<unsigned char>(std::lround(std::clamp(g, 0.f, 255.f)));
                p[2] = static_cast<unsigned char>(std::lround(std::clamp(b, 0.f, 255.f)));
                p[3] = static_cast<unsigned char>(std::lround(std::clamp(a, 0.f, 1.f) * 255.f));
            }
        }
        auto tex = new CCTexture2D();
        if (!tex->initWithData(px.data(), kCCTexture2DPixelFormat_RGBA8888, kTexW, kTexH, CCSize(kTexW, kTexH))) {
            delete tex;
            return nullptr;
        }
        tex->autorelease();
        tex->setAntiAliasTexParameters(); // bilinear
        return tex;
    }

    RankBackdrop* RankBackdrop::create(CCSize size, float unit, RankBracket bracket) {
        if (bracket == RankBracket::None) return nullptr;
        auto ret = new RankBackdrop();
        if (ret->init(size, unit, bracket)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool RankBackdrop::init(CCSize size, float unit, RankBracket bracket) {
        if (!CCNode::init()) return false;
        this->setContentSize(size);
        this->setAnchorPoint(CCPoint{0.f, 0.f});

        // Glow: stretched over the full width and the full height, bottom-left anchored at (0, 0).
        if (auto tex = makeGlowTexture(bracket)) {
            if (auto glow = CCSprite::createWithTexture(tex)) {
                // straight alpha, whatever the engine decided for this texture (same as ReactiveBackground)
                glow->setOpacityModifyRGB(false);
                glow->setBlendFunc(ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
                // texture content size = pixels / content scale factor: scale from the sprite's real content size
                auto cs = glow->getContentSize();
                glow->setAnchorPoint(CCPoint{0.f, 0.f});
                glow->setPosition(CCPoint{0.f, 0.f});
                glow->setScaleX(size.width / std::max(1.f, cs.width));
                glow->setScaleY(size.height / std::max(1.f, cs.height));
                this->addChild(glow, 0);
            }
        } else {
            log::warn("Atlas rank backdrop: could not create the glow texture");
        }

        // Particles
        AshField* ash = nullptr;
        if (bracket == RankBracket::First) ash = AshField::createTwoColor(size, unit, th::pal().rankWhite, th::pal().rankGold, 1.f / 3.f);
        else ash = AshField::create(size, unit, bracketColor(bracket), false);
        if (ash) this->addChild(ash, 1);
        return true;
    }
}
