#pragma once

#include "../data/Skills.hpp"

#include <Geode/Geode.hpp>
#include <array>
#include <cstdint>

namespace atlas {
    // The 8-axis skill radar used by the Advisor page and the Profile page. A node whose ORIGIN is the centre
    // of the web (position it where the centre should be). Draw order: rings + spokes (z0) -> translucent fill
    // (z1) -> outline (z2) -> dots (z3) -> labels (z4). The fill, outline and dots all use the same 8 vertices.
    class SkillWeb : public cocos2d::CCNode {
    public:
        static constexpr int kAxes = 8;

        // radius        outer ring radius in GD units
        // values        per axis, any unit: drawn relative to the largest (SkillScale.hpp); axis 0 is at the top, clockwise
        // tiers         shown after the name ("Name - T19"); 0 = no suffix
        // strongMask / weakMask  bit i set = axis i is strong / weak
        // showLabels    axis names outside the ring
        // labelScale    design px -> GD units (the page scale `s`), labels are 12 design px
        // showData      false = empty rings only (locked state)
        // showTiers     false = names only (compact Profile version)
        // labelPx       label font size in design px
        // maxLabelWidth > 0 shrinks a label wider than this (GD units)
        static SkillWeb* create(float radius, std::array<float, kAxes> values, std::array<int, kAxes> tiers,
                                uint8_t strongMask, uint8_t weakMask, bool showLabels, float labelScale,
                                bool showData = true, bool showTiers = true, float labelPx = 12.f,
                                float maxLabelWidth = 0.f);

        // Same thing from the computed web (axis tiers, strong / weak masks).
        // Shows data only when the web is unlocked and has at least one non-zero axis.
        static SkillWeb* createFromWeb(skills::Web const& web, float radius, bool showLabels, float labelScale,
                                       bool showTiers = true, float labelPx = 12.f, float maxLabelWidth = 0.f);

    protected:
        bool init(float radius, std::array<float, kAxes> const& values, std::array<int, kAxes> const& tiers,
                  uint8_t strongMask, uint8_t weakMask, bool showLabels, float labelScale, bool showData,
                  bool showTiers, float labelPx, float maxLabelWidth);
    };
}
