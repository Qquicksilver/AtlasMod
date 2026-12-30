#pragma once

#include "Surface.hpp"
#include "../data/Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>

// Atlas look: monochrome silver on black (dark) or on white (light). Every colour a page uses comes from the
// role-based palette below (th::pal()), so switching the theme only needs the page to be rebuilt.
namespace atlas::theme {
    using namespace geode::prelude;

    inline ccColor3B hex(unsigned int rgb) {
        return ccc3((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    }

    // ---- palette -----------------------------------------------------------------------------------------
    // One field per ROLE (what the colour is for), never per page. The dark values are the colours Atlas used before
    // v0.5; the light values are white / very light grey surfaces with near-black text.
    struct Palette {
        // surfaces
        ccColor3B bg;           // page background behind the Profile column (black + ash)
        ccColor3B column;       // page / Profile column background
        ccColor3B sidebar;      // sidebar background
        ccColor3B panel;        // cards
        ccColor3B panelInner;   // cards inside panels, back button, radio knob hole
        ccColor3B inset;        // thumbnail placeholder, badges, popup rows
        ccColor3B track;        // input fields, segmented-tab track, progress track, scrollbar track
        // borders
        ccColor3B border;       // 1px card / sidebar borders
        ccColor3B borderSoft;   // dimmed borders (disabled buttons, past rows)
        ccColor3B borderField;  // input fields, back button, popup rows
        ccColor3B borderStrong; // outlined buttons / chips
        ccColor3B borderHi;     // top-three rows, chip borders
        // text
        ccColor3B textStrong;   // page titles, big names
        ccColor3B textHi;       // values, selected labels
        ccColor3B heading;      // headline text (the old "silver")
        ccColor3B text;         // body text
        ccColor3B textSub;      // subtitles
        ccColor3B textDim;      // unselected tab labels, positions
        ccColor3B textMuted;    // captions
        ccColor3B textHint;     // small hints
        ccColor3B textFaint;    // disabled text
        // pills
        ccColor3B pillBg;       // selected nav pill / light chips
        ccColor3B pillHi;       // selected segment, accent bar
        ccColor3B pillText;     // text on pillBg / pillHi
        ccColor3B pillSoft;     // soft (dark in dark mode) pill fill
        // bars / decoration
        ccColor3B fillA;        // progress fill gradient start
        ccColor3B fillB;        // progress fill gradient end
        ccColor3B stripe;       // diagonal stripes of the thumbnail placeholder
        ccColor3B radioOff;     // unselected radio ring
        ccColor3B switchOff;    // switch track (off)
        ccColor3B knob;         // switch knob / slider knob
        ccColor3B scrollThumb;  // scrollbar thumb
        // skill web
        ccColor3B ringStroke;   // rings and spokes (drawn with alpha 0.9)
        ccColor3B webFill;      // translucent area fill (alpha 0.16)
        ccColor3B webLine;      // outline of the area
        ccColor3B webStrong;    // dot of a strong skill
        ccColor3B webWeak;      // dot of a weak skill / "weak" bars
        ccColor3B webWeakText;  // label of a weak skill
        ccColor3B webDot;       // dot of every other skill
        ccColor3B ashNone;
        // rank background (particles + bottom glow) per Pointercrate top-100 bracket
        ccColor3B rankWhite;    // #1 glow
        ccColor3B rankGold;     // #1
        ccColor3B rankBlue;     // #2-5
        ccColor3B rankYellow;   // #6-25
        ccColor3B rankGreen;    // #26-50
        ccColor3B rankRed;      // #51-100
        // "POSSIBLE HARDEST" tag (th::possibleHardestTag): warm gold / amber fill, dark text, darker outline
        ccColor3B possibleHardest;
    };

    inline Palette makeDark() {
        Palette p;
        p.bg = hex(0x000000);        p.column = hex(0x0E0F12);     p.sidebar = hex(0x0C0D10);
        p.panel = hex(0x15171B);     p.panelInner = hex(0x111317); p.inset = hex(0x1B1D22);
        p.track = hex(0x0E0F12);
        p.border = hex(0x2A2D33);    p.borderSoft = hex(0x262A30); p.borderField = hex(0x2E3238);
        p.borderStrong = hex(0x3A3F46); p.borderHi = hex(0x4A4F57);
        p.textStrong = hex(0xF2F3F5); p.textHi = hex(0xE6E8EB);    p.heading = hex(0xD6DAE0);
        p.text = hex(0xC9CDD3);      p.textSub = hex(0x9AA1AB);    p.textDim = hex(0xB8BEC7);
        p.textMuted = hex(0x7C828C); p.textHint = hex(0x8E959F);   p.textFaint = hex(0x565B64);
        p.pillBg = hex(0xD6DAE0);    p.pillHi = hex(0xE6E8EB);     p.pillText = hex(0x101114);
        p.pillSoft = hex(0x1E2025);
        p.fillA = hex(0x9AA1AB);     p.fillB = hex(0xE6E8EB);      p.stripe = hex(0x383D47);
        p.radioOff = hex(0x5B616B);  p.switchOff = hex(0x2A2D33);  p.knob = hex(0xE6E8EB);  p.scrollThumb = hex(0xD6DAE0);
        p.ringStroke = hex(0x3A3F47); p.webFill = hex(0xD6DAE0);   p.webLine = hex(0xD6DAE0);
        p.webStrong = hex(0xF2F3F5); p.webWeak = hex(0x6B7280);   p.webWeakText = hex(0x8E959F);
        p.webDot = hex(0xB8BEC7);
        p.ashNone = hex(0x2A2D33);
        p.rankWhite = hex(0xFFFFFF); p.rankGold = hex(0xF2C94C);   p.rankBlue = hex(0x3B82F6);
        p.rankYellow = hex(0xFACC15); p.rankGreen = hex(0x22C55E); p.rankRed = hex(0xEF4444);
        p.possibleHardest = hex(0xF2B63C);
        return p;
    }

    inline Palette makeLight() {
        Palette p;
        p.bg = hex(0xE4E7EC);        p.column = hex(0xF4F5F7);     p.sidebar = hex(0xEBEDF1);
        p.panel = hex(0xFFFFFF);     p.panelInner = hex(0xF6F7F9); p.inset = hex(0xE8EBEF);
        p.track = hex(0xE6E9ED);
        p.border = hex(0xD6DAE0);    p.borderSoft = hex(0xE2E5EA); p.borderField = hex(0xCBD0D8);
        p.borderStrong = hex(0xB9BFC8); p.borderHi = hex(0x8B93A0);
        p.textStrong = hex(0x0E1013); p.textHi = hex(0x1A1D22);    p.heading = hex(0x14171B);
        p.text = hex(0x2C3139);      p.textSub = hex(0x4A515B);    p.textDim = hex(0x4F5661);
        p.textMuted = hex(0x69717D); p.textHint = hex(0x7A8290);   p.textFaint = hex(0x9AA1AB);
        p.pillBg = hex(0x1F2430);    p.pillHi = hex(0x1F2430);     p.pillText = hex(0xFFFFFF);
        p.pillSoft = hex(0xE6E9EE);
        p.fillA = hex(0x6B7280);     p.fillB = hex(0x1F2430);      p.stripe = hex(0xD2D7DE);
        p.radioOff = hex(0xA3AAB4);  p.switchOff = hex(0xC3C9D1);  p.knob = hex(0xFFFFFF);  p.scrollThumb = hex(0xA3AAB4);
        p.ringStroke = hex(0xC5CBD3); p.webFill = hex(0x1F2430);   p.webLine = hex(0x1F2430);
        p.webStrong = hex(0x0E1013); p.webWeak = hex(0x9AA1AB);   p.webWeakText = hex(0x7A8290);
        p.webDot = hex(0x4F5661);
        p.ashNone = hex(0xD9DDE3);
        p.rankWhite = hex(0xFFFFFF); p.rankGold = hex(0xD9A400);   p.rankBlue = hex(0x2563EB);
        p.rankYellow = hex(0xE0B400); p.rankGreen = hex(0x16A34A); p.rankRed = hex(0xDC2626);
        p.possibleHardest = hex(0xE59F0C);
        return p;
    }

    namespace detail {
        struct State {
            bool light = false;
            ccColor3B accent = ccc3(0xD6, 0xDA, 0xE0);
            Palette pal = makeDark();
            float unit = 1.f;
            bool reactive = false;     // Reactive Background active (dark mode + setting on): surfaces are translucent
            float panelAlpha = 0.3f;   // fill opacity of translucent surfaces
        };
        inline State& state() {
            static State s;
            return s;
        }
    }

    inline Palette const& pal() { return detail::state().pal; }
    inline bool isLight() { return detail::state().light; }

    inline void setLight(bool light) {
        auto& s = detail::state();
        s.light = light;
        s.pal = light ? makeLight() : makeDark();
    }
    // ---- Reactive Background mode -------------------------------------------------------------------------------
    // AtlasLayer::loadTheme sets these from the saved settings (reactive = setting on AND dark mode). When active, every
    // SURFACE role (column, sidebar, panel, panelInner, track) drawn through th::panel() / th::surfaceRect() becomes a
    // translucent ui::Surface and full-width page backgrounds disappear (th::pageBackground()), so the reactive black +
    // gradient behind shows through. Text, thumbnails (inset), pills, the skill web and the gradient buttons are not
    // surface roles and stay opaque.
    inline bool reactive() { return detail::state().reactive; }
    inline float panelAlpha() { return detail::state().panelAlpha; }
    inline void setReactive(bool on) { detail::state().reactive = on; }
    inline void setPanelAlpha(float a) { detail::state().panelAlpha = std::clamp(a, 0.f, 1.f); }

    inline bool sameColor(ccColor3B a, ccColor3B b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

    // The palette roles that turn translucent in reactive mode.
    inline bool isSurface(ccColor3B c) {
        auto const& p = detail::state().pal;
        return sameColor(c, p.column) || sameColor(c, p.sidebar) || sameColor(c, p.panel) ||
               sameColor(c, p.panelInner) || sameColor(c, p.track);
    }

    inline void setAccent(ccColor3B c) { detail::state().accent = c; }
    inline ccColor3B rawAccent() { return detail::state().accent; }

    // The accent colour as drawn: on light surfaces a bright accent (the default silver, gold, green) is darkened so
    // the outline stays visible; dark mode uses it as chosen.
    inline ccColor3B accent() {
        auto c = detail::state().accent;
        if (!detail::state().light) return c;
        float lum = (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.f;
        if (lum <= 0.55f) return c;
        return ccc3(static_cast<GLubyte>(c.r * 0.6f), static_cast<GLubyte>(c.g * 0.6f), static_cast<GLubyte>(c.b * 0.6f));
    }

    // Design pixel -> GD unit factor (set by AtlasLayer); the accent outline of gradient buttons is 1.5 design pixels.
    inline void setUnit(float u) { detail::state().unit = u; }
    inline float outlineW() { return std::max(1.f, 1.5f * detail::state().unit); }

    // CCDrawNode blends with GL_ONE / GL_ONE_MINUS_SRC_ALPHA, so every colour with alpha < 1 must be premultiplied
    // (rgb *= a). Use this for ALL translucent CCDrawNode colours; opaque colours can use ccc4f directly.
    inline ccColor4F pm(float r, float g, float b, float a) {
        return ccc4f(r * a, g * a, b * a, a);
    }
    inline ccColor4F pm(unsigned int rgb, float a) {
        return pm(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, a);
    }
    inline ccColor4F pm(ccColor3B c, float a) {
        return pm(c.r / 255.f, c.g / 255.f, c.b / 255.f, a);
    }
    // Opaque ccColor4F from a ccColor3B (alpha < 1 must go through pm()).
    inline ccColor4F c4f(ccColor3B c, float a = 1.f) {
        return ccc4f(c.r / 255.f, c.g / 255.f, c.b / 255.f, a);
    }

    // ---- fonts ---------------------------------------------------------------------------------------------------
    // Atlas draws its text in Montserrat (resources/fonts, licence OFL.txt next to it; mod.json "resources"."fonts",
    // built into a BMFont by the Geode CLI). These two functions are the only place that names the fonts. If a font
    // cannot be loaded, GD's old one is used instead. The charset is printable ASCII: all text reaching a label is.
    inline constexpr char const* kGdBold = "bigFont.fnt";
    inline constexpr char const* kGdText = "chatFont.fnt";
    inline constexpr char const* kGdTitle = "goldFont.fnt"; // only as a size reference (popup titles)

    // A missing / unreadable .fnt makes CCLabelBMFont::create return null, or a label without a line height.
    inline bool fontUsable(char const* font) {
        auto probe = CCLabelBMFont::create("Ag", font);
        return probe && probe->getContentSize().height > 0.f;
    }
    inline char const* fontBold() {
        static char const* font = fontUsable("atlasBold.fnt"_spr) ? "atlasBold.fnt"_spr : kGdBold;
        return font;
    }
    inline char const* fontText() {
        static char const* font = fontUsable("atlasText.fnt"_spr) ? "atlasText.fnt"_spr : kGdText;
        return font;
    }

    // Design sizes are CSS font sizes and a "line" is 1.2 x that size. Montserrat's own line (what the BMFont reports)
    // is 1.219 em = (ascender 968 + descender 251) / 1000, so a label has to be 1.219 / 1.2 larger than "make the
    // line fit" for its capitals (0.7 em) to be 0.7 x the CSS size. GD's fonts keep a factor of 1.
    inline float capFactor(char const* font) {
        bool own = std::string_view(font) != kGdBold && std::string_view(font) != kGdText;
        return own ? 1.219f / 1.2f : 1.f;
    }

    inline CCLabelBMFont* label(std::string const& text, char const* font, float scale,
                                ccColor3B color = pal().heading, GLubyte opacity = 255) {
        auto l = CCLabelBMFont::create(text.c_str(), font);
        l->setScale(scale);
        l->setColor(color);
        l->setOpacity(opacity);
        return l;
    }

    // Rounded rectangle, anchored at its bottom-left corner.
    inline NineSlice* rounded(CCSize size, ccColor3B color, GLubyte opacity = 255) {
        // square02b is GD's WHITE rounded square, so setColor gives the exact color
        // (square02 is a dark texture that tinting can't lighten).
        auto p = NineSlice::create("square02b_001.png");
        p->setScaleMultiplier(0.5f);
        p->setContentSize(size);
        p->setAnchorPoint({0.f, 0.f});
        p->setColor(color);
        p->setOpacity(opacity);
        return p;
    }

    // Panel = border-colored rounded rect with a slightly smaller fill on top (1px border).
    // Returns a node of exactly `size`, anchored bottom-left.
    inline CCNode* panel(CCSize size, ccColor3B fill, ccColor3B border) {
        if (detail::state().reactive && isSurface(fill)) {
            // translucent fill + 80 % border ring (live "Panel opacity", see ui/Surface)
            float radius = 12.f * detail::state().unit;
            return ui::Surface::create(size, fill, border, detail::state().panelAlpha, radius, true);
        }
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({0.f, 0.f});
        auto outer = rounded(size, border);
        node->addChild(outer, 0);
        auto inner = rounded({size.width - 2.f, size.height - 2.f}, fill);
        inner->setPosition({1.f, 1.f});
        node->addChild(inner, 1);
        return node;
    }
    inline CCNode* panel(CCSize size) {
        return panel(size, pal().panel, pal().border);
    }
    inline CCNode* panel(CCSize size, ccColor3B fill) {
        return panel(size, fill, pal().border);
    }

    // Panel with the accent colour as its outline (outlined buttons, selected cards).
    inline CCNode* accentPanel(CCSize size, ccColor3B fill) {
        return panel(size, fill, accent());
    }

    // Filled rectangle with no rounding.
    inline CCLayerColor* rect(CCSize size, ccColor3B color, GLubyte opacity = 255) {
        auto l = CCLayerColor::create(ccc4(color.r, color.g, color.b, opacity), size.width, size.height);
        l->ignoreAnchorPointForPosition(false);
        l->setAnchorPoint({0.f, 0.f});
        return l;
    }

    // Full-width page background: the opaque column colour, or nothing at all in reactive mode (the page sits on the
    // reactive black). Anchored bottom-left like rect().
    inline CCNode* pageBackground(CCSize size) {
        if (detail::state().reactive) {
            auto node = CCNode::create();
            node->setContentSize(size);
            node->setAnchorPoint({0.f, 0.f});
            return node;
        }
        return rect(size, pal().column);
    }

    // Large background rectangle of a surface role (sidebar, the Profile column): translucent in reactive mode.
    inline CCNode* surfaceRect(CCSize size, ccColor3B color) {
        if (detail::state().reactive && isSurface(color)) {
            return ui::Surface::create(size, color, color, detail::state().panelAlpha, 0.f, false);
        }
        return rect(size, color);
    }

    // Shrinks a label (or any node) so its width never exceeds maxWidth.
    inline void fitWidth(CCNode* node, float maxWidth) {
        float w = node->getContentSize().width * node->getScale();
        if (w > maxWidth && w > 0.f) node->setScale(node->getScale() * maxWidth / w);
    }
}

// ---- helpers that depend on the layout unit ---------------------------------
namespace atlas::theme {
    // Line height of a BMFont at scale 1 (measured once per font).
    inline float lineHeight(char const* font) {
        static std::unordered_map<std::string, float> cache;
        auto it = cache.find(font);
        if (it != cache.end()) return it->second;
        auto probe = CCLabelBMFont::create("Ag", font);
        float h = probe ? probe->getContentSize().height : 40.f;
        if (h <= 0.f) h = 40.f;
        cache[font] = h;
        return h;
    }

    // Label whose line height is `designPx` design pixels (1280x720 reference),
    // `unit` converts design pixels to GD units.
    inline CCLabelBMFont* labelPx(std::string const& text, char const* font, float designPx, float unit,
                                  ccColor3B color = pal().heading, GLubyte opacity = 255) {
        auto l = label(text, font, 1.f, color, opacity);
        l->setScale(designPx * unit * capFactor(font) / lineHeight(font));
        return l;
    }

    // For places laid out in GD units (popups): the scale that gives `font` the line height `gdFont` has at `gdScale`.
    inline float sameLine(char const* gdFont, char const* font, float gdScale) {
        return gdScale * lineHeight(gdFont) / lineHeight(font);
    }

    // label() sized like GD's bigFont (bold) / chatFont at `gdScale`.
    inline CCLabelBMFont* labelGD(std::string const& text, bool bold, float gdScale, ccColor3B color = pal().heading,
                                  GLubyte opacity = 255) {
        char const* font = bold ? fontBold() : fontText();
        return label(text, font, sameLine(bold ? kGdBold : kGdText, font, gdScale), color, opacity);
    }

    // A one-line geode::TextInput with the Atlas text font, the same size on screen as TextInput::create(width, ...)
    // with chatFont (height = line x 0.6 + 8, text at 0.6, placeholder at 0.5 of that font).
    inline TextInput* textInput(float width, std::string placeholder) {
        float line = lineHeight(kGdText);
        auto input = TextInput::create(CCSize{width, line * 0.6f + 8.f}, std::move(placeholder), fontText());
        input->setFontScale(sameLine(kGdText, fontText(), 0.6f));
        input->setPlaceholderScale(sameLine(kGdText, fontText(), 0.5f));
        return input;
    }

    // The "POSSIBLE HARDEST" pill used everywhere (Atlas pages, GD's level cells and the level info screen), so all
    // places look the same: amber fill (palette.possibleHardest), dark text, 1-unit darker outline, the bold font.
    // `scale` = GD units per design pixel (Atlas pages pass their `s` / unit); the pill is 20 design px high. The returned
    // node has its real size in contentSize (anchor 0.5, 0.5), so callers lay it out with getContentSize() and must not
    // scale it again.
    inline CCNode* possibleHardestTag(float scale) {
        float h = 20.f * scale;
        auto lbl = label("POSSIBLE HARDEST", fontBold(), 1.f, ccc3(0x1B, 0x14, 0x05));
        lbl->setScale(h * 0.62f / lineHeight(fontBold()));
        float w = lbl->getContentSize().width * lbl->getScale() + h * 0.9f;

        auto fill = pal().possibleHardest;
        auto edge = ccc3(static_cast<GLubyte>(fill.r * 0.7f), static_cast<GLubyte>(fill.g * 0.7f), static_cast<GLubyte>(fill.b * 0.7f));
        float b = std::max(0.6f, scale);

        auto node = CCNode::create();
        node->setContentSize({w, h});
        node->setAnchorPoint({0.5f, 0.5f});
        node->addChild(rounded({w, h}, edge), 0);
        auto inner = rounded({w - 2.f * b, h - 2.f * b}, fill);
        inner->setPosition({b, b});
        node->addChild(inner, 1);
        lbl->setPosition({w / 2.f, h / 2.f});
        node->addChild(lbl, 2);
        return node;
    }

    // Puts a POSSIBLE HARDEST tag into the TOP-RIGHT corner of a card / row of `size` (children of `card`), `margin`
    // from both edges and never wider than `maxWidth`. Returns the width it takes.
    inline float cornerTag(CCNode* card, CCSize size, float margin, float scale, float maxWidth) {
        auto tag = possibleHardestTag(scale);
        fitWidth(tag, maxWidth);
        float w = tag->getContentSize().width * tag->getScale();
        float h = tag->getContentSize().height * tag->getScale();
        tag->setPosition({size.width - margin - w / 2.f, size.height - margin - h / 2.f});
        card->addChild(tag, 8);
        return w;
    }

    // Colours that are NOT themed: the blue gradient buttons, the red reset button and text drawn on them.
    inline ccColor3B const kWhite = ccc3(0xFF, 0xFF, 0xFF);
    inline ccColor3B const kBlueFrom = ccc3(0x25, 0x63, 0xEB);
    inline ccColor3B const kBlueTo = ccc3(0x60, 0xA5, 0xFA);
    inline ccColor3B const kRedFrom = ccc3(0xDC, 0x26, 0x26);
    inline ccColor3B const kRedTo = ccc3(0xF8, 0x71, 0x71);
    // Gradients of the buttons themselves: white text has no font outline, so both ends keep a 4.5:1 contrast
    // (#1D4ED8 6.7, #2A6BE8 4.8, #B91C1C 6.5, #DC2626 4.8).
    inline ccColor3B const kButtonBlueFrom = ccc3(0x1D, 0x4E, 0xD8);
    inline ccColor3B const kButtonBlueTo = ccc3(0x2A, 0x6B, 0xE8);
    inline ccColor3B const kButtonRedFrom = ccc3(0xB9, 0x1C, 0x1C);
    inline ccColor3B const kButtonRedTo = ccc3(0xDC, 0x26, 0x26);
    // Blue / red TEXT on the page (not on a button): the darker shade on light surfaces.
    inline ccColor3B blueText() { return isLight() ? kBlueFrom : kBlueTo; }
    inline ccColor3B redText() { return isLight() ? kRedFrom : kRedTo; }

    // ---- selected / highlighted look ---------------------------------------------------------------------------
    // Selected tabs and options and highlighted pills are an OUTLINE with light text (pal().heading), never a light
    // fill with dark text. The outline is the accent colour; with the default accent it is white (dark mode) or the
    // dark heading colour (light mode).
    inline ccColor3B selectColor() {
        if (!sameColor(rawAccent(), hex(atlas::settings::kDefaultAccent))) return accent();
        return isLight() ? pal().heading : kWhite;
    }

    // The outline: a rounded rectangle drawn with opaque line segments (round caps join them), 2 design units wide,
    // nothing in the middle. No clipping. A node of exactly `size`, anchored bottom-left.
    inline CCNode* accentOutline(CCSize size) {
        float half = std::max(0.5f, detail::state().unit); // half of the line width
        float w = size.width, h = size.height;
        float r = std::max(0.f, std::min(8.f * detail::state().unit, std::min(w, h) / 2.f - half));
        auto color = c4f(selectColor());
        auto draw = CCDrawNode::create();
        draw->setContentSize(size);
        draw->setAnchorPoint({0.f, 0.f});

        // corner centres, counter-clockwise from the top right; each arc covers 90 degrees
        CCPoint const centres[4] = {
            CCPoint{w - half - r, h - half - r}, CCPoint{half + r, h - half - r},
            CCPoint{half + r, half + r}, CCPoint{w - half - r, half + r},
        };
        constexpr int kSteps = 6;
        constexpr float kQuarter = 1.57079633f;
        auto at = [&](int corner, int step) {
            float a = kQuarter * (static_cast<float>(corner) + static_cast<float>(step) / static_cast<float>(kSteps));
            return CCPoint{centres[corner].x + std::cos(a) * r, centres[corner].y + std::sin(a) * r};
        };
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i < kSteps; i++) draw->drawSegment(at(c, i), at(c, i + 1), half, color);
            draw->drawSegment(at(c, kSteps), at((c + 1) % 4, 0), half, color);
        }
        return draw;
    }

    // Horizontal two-colour fill clipped to a rounded rect. Same recipe as ScrollLayer's own clip
    // (CCClippingNode + NineSlice stencil + alpha threshold, geode610 loader/src/ui/nodes/ScrollLayer.cpp:85-87,189-191).
    // Returns a node of exactly `size`, anchored bottom-left. `opacity` < 255 dims it.
    inline CCNode* gradientFill(CCSize size, ccColor3B from, ccColor3B to, GLubyte opacity = 255) {
        auto stencil = rounded(size, kWhite);
        auto clip = CCClippingNode::create(stencil);
        clip->setAlphaThreshold(0.05f);
        clip->setContentSize(size);
        clip->setAnchorPoint({0.f, 0.f});

        auto grad = CCLayerGradient::create(ccc4(from.r, from.g, from.b, 255), ccc4(to.r, to.g, to.b, 255), ccp(1.f, 0.f));
        grad->setContentSize(size);
        grad->ignoreAnchorPointForPosition(false);
        grad->setAnchorPoint({0.f, 0.f});
        grad->setPosition({0.f, 0.f});
        if (opacity < 255) {
            grad->setStartOpacity(opacity);
            grad->setEndOpacity(opacity);
        }
        grad->updateColor();
        clip->addChild(grad);
        return clip;
    }

    // Gradient button used for everything that opens a level or another page (kButtonBlue*) and for the
    // reset button (kButtonRed*): horizontal gradient clipped to a rounded rect, white bold text, and a
    // 1.5px outline in the accent colour. Returns a node of exactly `size` (anchor 0.5, 0.5); wrap it in a
    // CCMenuItemSpriteExtra yourself or use gradientButton() below. `dimmed` greys it out (loading state).
    inline CCNode* gradientSpriteColored(CCSize size, std::string const& text, ccColor3B from, ccColor3B to,
                                         bool dimmed = false) {
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({0.5f, 0.5f});

        float o = outlineW();
        // dimmed on a light page: less see-through, or the white text disappears
        GLubyte dim = isLight() ? 185 : 120;
        node->addChild(rounded(size, accent(), dimmed ? dim : 255), 0);
        auto fill = gradientFill({size.width - 2.f * o, size.height - 2.f * o}, from, to, dimmed ? dim : 255);
        fill->setPosition({o, o});
        node->addChild(fill, 1);

        auto l = label(text, fontBold(), 1.f, kWhite, dimmed ? 210 : 255);
        float h = lineHeight(fontBold());
        l->setScale(size.height * 0.48f / h);
        fitWidth(l, size.width - size.height * 0.6f);
        l->setPosition({size.width / 2.f, size.height / 2.f});
        node->addChild(l, 2);
        return node;
    }

    inline CCNode* gradientSprite(CCSize size, std::string const& text, bool dimmed = false) {
        return gradientSpriteColored(size, text, kButtonBlueFrom, kButtonBlueTo, dimmed);
    }

    inline CCMenuItemSpriteExtra* gradientButton(CCSize size, std::string const& text, CCObject* target,
                                                 SEL_MenuHandler selector, bool dimmed = false) {
        auto btn = CCMenuItemSpriteExtra::create(gradientSprite(size, text, dimmed), target, selector);
        if (dimmed) btn->setEnabled(false);
        return btn;
    }
}
