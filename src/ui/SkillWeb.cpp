#include "SkillWeb.hpp"
#include "../data/Skills.hpp"
#include "Theme.hpp"

#include <algorithm>
#include <cmath>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    namespace {
        constexpr float kPi = 3.14159265f;
        constexpr float kMinValue = 0.03f; // a 0 value still gets a tiny spike so the shape never collapses

        // The ONE angle function (rings, spokes, vertices, labels): axis 0 at the top, clockwise.
        float angleOf(int i) {
            return kPi / 2.f - i * (2.f * kPi / SkillWeb::kAxes);
        }
    }

    SkillWeb* SkillWeb::create(float radius, std::array<float, kAxes> values, std::array<int, kAxes> tiers,
                               uint8_t strongMask, uint8_t weakMask, bool showLabels, float labelScale,
                               bool showData, bool showTiers, float labelPx, float maxLabelWidth) {
        auto ret = new SkillWeb();
        if (ret->init(radius, values, tiers, strongMask, weakMask, showLabels, labelScale, showData, showTiers,
                      labelPx, maxLabelWidth)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    SkillWeb* SkillWeb::createFromWeb(skills::Web const& web, float radius, bool showLabels, float labelScale,
                                      bool showTiers, float labelPx, float maxLabelWidth) {
        std::array<float, kAxes> values{};
        std::array<int, kAxes> tiers{};
        uint8_t strong = 0, weak = 0;
        bool hasData = false;
        for (int i = 0; i < kAxes; i++) {
            auto const& axis = web.axes[i];
            values[i] = axis.value / skills::kTierMax;
            tiers[i] = static_cast<int>(std::lround(axis.value));
            if (axis.strong) strong |= static_cast<uint8_t>(1u << i);
            if (axis.weak) weak |= static_cast<uint8_t>(1u << i);
            hasData = hasData || axis.value > 0.f;
        }
        bool showData = web.unlocked && hasData;
        if (!web.unlocked) { tiers = {}; strong = weak = 0; }
        return create(radius, values, tiers, strong, weak, showLabels, labelScale, showData, showTiers, labelPx,
                      maxLabelWidth);
    }

    bool SkillWeb::init(float radius, std::array<float, kAxes> const& values, std::array<int, kAxes> const& tiers,
                        uint8_t strongMask, uint8_t weakMask, bool showLabels, float labelScale, bool showData,
                        bool showTiers, float labelPx, float maxLabelWidth) {
        if (!CCNode::init()) return false;
        this->setContentSize({radius * 2.f, radius * 2.f});
        // Everything is drawn around local (0,0) = the web centre, so the node's position IS the centre.
        // (A 0.5 anchor would shift the drawing down-left by one radius.)
        this->setAnchorPoint({0.f, 0.f});

        auto at = [&](int i, float f) {
            float a = angleOf(i);
            return CCPoint{std::cos(a) * radius * f, std::sin(a) * radius * f};
        };

        float thin = std::max(0.4f, 0.5f * labelScale);
        ccColor4F none = ccc4f(0.f, 0.f, 0.f, 0.f);

        // ---- rings + spokes (z0): dim, premultiplied ----
        auto grid = CCDrawNode::create();
        this->addChild(grid, 0);
        auto gridColor = th::pm(th::pal().ringStroke, 0.9f);
        for (int ring = 1; ring <= 4; ring++) {
            for (int i = 0; i < kAxes; i++) {
                grid->drawSegment(at(i, ring / 4.f), at((i + 1) % kAxes, ring / 4.f), thin, gridColor);
            }
        }
        for (int i = 0; i < kAxes; i++) grid->drawSegment({0.f, 0.f}, at(i, 1.f), thin, gridColor);

        // ---- data: ONE vertex array shared by fill, outline and dots ----
        if (showData) {
            CCPoint v[kAxes];
            for (int i = 0; i < kAxes; i++) {
                float f = std::clamp(values[i], 0.f, 1.f);
                if (f <= 0.f) f = kMinValue;
                v[i] = at(i, f);
            }

            // fill (z1): triangles (centre, v[i], v[i+1]), premultiplied 16% wash, no border
            auto fill = CCDrawNode::create();
            this->addChild(fill, 1);
            auto wash = th::pm(th::pal().webFill, 0.16f);
            for (int i = 0; i < kAxes; i++) {
                CCPoint tri[3] = {{0.f, 0.f}, v[i], v[(i + 1) % kAxes]};
                fill->drawPolygon(tri, 3, wash, 0.f, none);
            }

            // outline (z2): opaque (palette webLine), ~1 design unit, joining the vertices in order
            auto line = CCDrawNode::create();
            this->addChild(line, 2);
            auto lineColor = th::c4f(th::pal().webLine);
            float lineW = std::min(std::max(0.5f, 1.f * labelScale), std::max(0.3f, radius * 0.0125f));
            for (int i = 0; i < kAxes; i++) line->drawSegment(v[i], v[(i + 1) % kAxes], lineW, lineColor);

            // dots (z3): drawCircle (drawDot renders squares in GD), centred exactly on the vertices
            auto dots = CCDrawNode::create();
            this->addChild(dots, 3);
            // sized for the big Advisor web, but never more than 2.5% of the radius (the small Profile web)
            float dotR = std::min(std::max(1.f, 4.f * labelScale), std::max(0.5f, radius * 0.025f));
            for (int i = 0; i < kAxes; i++) {
                auto c = th::c4f((strongMask >> i) & 1 ? th::pal().webStrong : (weakMask >> i) & 1 ? th::pal().webWeak : th::pal().webDot);
                dots->drawCircle(v[i], dotR, c, 0.f, none, 16);
            }
        }

        // ---- labels (z4), outside the outer ring ----
        if (showLabels) {
            for (int i = 0; i < kAxes; i++) {
                bool strong = (strongMask >> i) & 1, weak = (weakMask >> i) & 1;
                std::string text = skills::kAxes[i].name;
                if (showTiers && showData && tiers[i] > 0) text += fmt::format(" - T{}", tiers[i]);
                auto color = strong ? th::pal().webStrong : weak ? th::pal().webWeakText : th::pal().webDot;
                auto label = th::labelPx(text, strong ? "bigFont.fnt" : "chatFont.fnt", labelPx * 1.2f, labelScale, color);
                if (maxLabelWidth > 0.f) th::fitWidth(label, maxLabelWidth);

                float a = angleOf(i);
                float dx = std::cos(a), dy = std::sin(a);
                CCPoint p = at(i, 1.f) + CCPoint{dx * 14.f * labelScale, dy * 14.f * labelScale};
                // left / right / centre aligned by side
                float ax = dx > 0.3f ? 0.f : (dx < -0.3f ? 1.f : 0.5f);
                float ay = dy > 0.9f ? 0.f : (dy < -0.9f ? 1.f : 0.5f);
                label->setAnchorPoint({ax, ay});
                label->setPosition(p);
                this->addChild(label, 4);
            }
        }
        return true;
    }
}
