#include "SettingsPage.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "AtlasLayer.hpp"
#include "../audio/AtlasMusic.hpp"
#include "../hooks/GDBackgrounds.hpp"
#include "../data/AtlasServer.hpp"
#include "../data/Settings.hpp"
#include "../data/Update.hpp"
#include "../platform/FolderPick.hpp"

#include <Geode/ui/ColorPickPopup.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // ---- constants (880-wide design space, multiplied by s = pageWidth / 880, same as the Advisor) --------------------
    namespace {
        constexpr float kDesignW = 880.f;
        constexpr float kPad = 32.f;
        constexpr float kContentW = kDesignW - 2.f * kPad; // 816
        constexpr float kInner = 20.f;                     // padding inside a card
        constexpr float kLine = 1.2f;                      // design sizes are CSS-like; labelPx wants a line height

        // home screen
        constexpr float kHomeFirstTop = 110.f;
        constexpr float kHomeCardH = 84.f;
        constexpr float kHomeStride = 96.f;

        // appearance screen
        constexpr float kBackTop = 32.f;
        constexpr float kBackH = 30.f;
        constexpr float kResetTop = 136.f;
        constexpr float kResetH = 44.f;
        constexpr float kCardGap = 14.f;
        constexpr float kAccentH = 150.f;
        constexpr float kSwitchCardH = 72.f;
        constexpr float kVolumeH = 92.f;
        constexpr float kMusicBaseH = 122.f;   // title, description and the three mode buttons
        constexpr float kMusicFolderH = 70.f;  // extra height of the "Custom folder" rows

        struct Category {
            char const* title;
            char const* desc;
        };
        constexpr Category kCategories[] = {
            {"Appearance", "Accent color, light mode and background music"},
            {"Account", "Your online profile: who can see it, publishing and deleting it"},
        };
        constexpr int kCategoryCount = 2;
        // "About Atlas" card under the categories
        constexpr float kAboutTop = kHomeFirstTop + kCategoryCount * kHomeStride + 8.f;
        constexpr float kAboutH = 180.f;

        struct Preset {
            char const* name;
            unsigned rgb;
        };
        constexpr Preset kPresets[] = {
            {"Silver", 0xD6DAE0}, {"Blue", 0x60A5FA}, {"Purple", 0xA78BFA},
            {"Green", 0x4ADE80}, {"Gold", 0xFACC15}, {"Red", 0xF87171},
        };
        constexpr int kPresetCount = 6;

        struct ModeOption {
            char const* name;
            settings::MusicMode mode;
        };
        constexpr ModeOption kModes[] = {
            {"Off", settings::MusicMode::Off},
            {"Geometry Dash menu music", settings::MusicMode::GDMenu},
            {"Custom folder", settings::MusicMode::Custom},
        };

        CCLabelBMFont* lab(std::string const& t, bool bold, float px, float s, ccColor3B color) {
            return th::labelPx(t, bold ? th::fontBold() : th::fontText(), px * kLine, s, color);
        }

        float labW(CCNode* n) {
            return n->getContentSize().width * n->getScale();
        }

        CCLabelBMFont* put(CCNode* parent, CCLabelBMFont* l, float x, float y, float ax = 0.f, int z = 4) {
            l->setAnchorPoint({ax, 0.5f});
            l->setPosition({x, y});
            parent->addChild(l, z);
            return l;
        }

        // One card inside the scroll content. Coordinates inside are design units measured from the card's top-left.
        struct Sec {
            CCNode* node = nullptr;
            ui::ScrollMenu* menu = nullptr;
            float w = 0.f, h = 0.f, s = 1.f;
            float x(float v) const { return v * s; }
            float y(float top) const { return (h - top) * s; }
        };

        Sec makeSec(CCNode* layer, float contentH, float s, float top, float h, ccColor3B fill, ccColor3B border) {
            Sec sec;
            sec.w = kContentW;
            sec.h = h;
            sec.s = s;
            sec.node = th::panel({kContentW * s, h * s}, fill, border);
            sec.node->setPosition({kPad * s, contentH - (top + h) * s});
            layer->addChild(sec.node, 3);
            sec.menu = ui::ScrollMenu::create();
            sec.menu->setPosition({0.f, 0.f});
            sec.menu->setContentSize(sec.node->getContentSize());
            sec.node->addChild(sec.menu, 6);
            return sec;
        }

        // A button laid out by its centre, in design units from the card's top-left.
        CCMenuItemSpriteExtra* addItem(Sec& sec, CCNode* sprite, SEL_MenuHandler handler, CCObject* target, float cx,
                                       float cy, int tag = 0) {
            auto item = CCMenuItemSpriteExtra::create(sprite, target, handler);
            item->setPosition({sec.x(cx), sec.y(cy)});
            item->setTag(tag);
            sec.menu->addChild(item);
            return item;
        }

        // Chevron (">" or "<") made of two segments, centred on `c`; `a` = half height.
        void addChevron(CCNode* parent, CCPoint c, float a, float radius, ccColor3B color, bool left) {
            auto draw = CCDrawNode::create();
            float dir = left ? -1.f : 1.f;
            auto col = th::c4f(color);
            draw->drawSegment({c.x - dir * a * 0.5f, c.y + a}, {c.x + dir * a * 0.5f, c.y}, radius, col);
            draw->drawSegment({c.x + dir * a * 0.5f, c.y}, {c.x - dir * a * 0.5f, c.y - a}, radius, col);
            parent->addChild(draw, 3);
        }

        // On / off switch, 52x28 design units. Track and knob follow the palette, outline = accent colour.
        CCNode* makeSwitch(bool on, float s) {
            float w = 52.f * s, h = 28.f * s;
            auto node = CCNode::create();
            node->setContentSize({w, h});
            node->setAnchorPoint({0.5f, 0.5f});
            node->addChild(th::accentPanel({w, h}, on ? th::pal().pillBg : th::pal().switchOff), 0);
            auto knob = CCDrawNode::create();
            ccColor4F none = ccc4f(0.f, 0.f, 0.f, 0.f);
            // drawCircle, never drawDot (GD draws dots as squares)
            knob->drawCircle({on ? w - 14.f * s : 14.f * s, h / 2.f}, 9.f * s, th::c4f(on ? th::pal().pillText : th::pal().knob), 0.f, none, 24);
            node->addChild(knob, 1);
            return node;
        }

        // Left-truncates a long path ("...\Music\Chill") so it fits one line.
        std::string shortenPath(std::string const& p, size_t maxChars) {
            if (p.size() <= maxChars) return p;
            return "..." + p.substr(p.size() - (maxChars - 3));
        }

        std::string hexText(unsigned rgb) {
            return fmt::format("#{:06X}", rgb & 0xFFFFFF);
        }
    }

    // ---- lifecycle ----------------------------------------------------------------------------------------------
    SettingsPage* SettingsPage::create(CCSize size, float unit, int screen, std::function<void(int)> onScreen,
                                       std::function<void()> onTheme) {
        auto ret = new SettingsPage();
        if (ret->init(size, unit, screen, std::move(onScreen), std::move(onTheme))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool SettingsPage::init(CCSize size, float unit, int screen, std::function<void(int)> onScreen,
                            std::function<void()> onTheme) {
        if (!CCNode::init()) return false;
        (void)unit;
        m_size = size;
        m_s = size.width / kDesignW;
        m_screen = screen == ScreenAppearance || screen == ScreenAccount ? screen : static_cast<int>(ScreenHome);
        m_onScreen = std::move(onScreen);
        m_onTheme = std::move(onTheme);
        m_contentH = size.height;
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        // Full width background, no side gaps.
        this->addChild(th::pageBackground(size), 0);

        m_scroll = ui::makeScroll(this, size, {0.f, 0.f}, 1, 4.f);
        this->rebuild(true);
        return true;
    }

    void SettingsPage::rebuildLater(bool toTop) {
        WeakRef<SettingsPage> weak = this;
        geode::queueInMainThread([weak, toTop] {
            if (auto self = weak.lock()) self->rebuild(toTop);
        });
    }

    void SettingsPage::setScreen(int screen) {
        m_screen = screen;
        if (m_onScreen) m_onScreen(screen);
        this->rebuildLater(true);
    }

    float SettingsPage::appearanceHeight() const {
        bool custom = settings::musicMode() == settings::MusicMode::Custom;
        float y = kResetTop + kResetH + 16.f;
        y += kAccentH + kCardGap;
        y += kSwitchCardH + kCardGap;
        y += kSwitchCardH + kCardGap; // Reactive Background
        y += kVolumeH + kCardGap;     // Pulse intensity
        y += kVolumeH + kCardGap;     // Pulse sync offset
        y += kVolumeH + kCardGap;     // Panel opacity
        y += kSwitchCardH + kCardGap; // Swap all BGs with reactive
        y += kMusicBaseH + (custom ? kMusicFolderH : 0.f) + kCardGap;
        y += kSwitchCardH + kCardGap;
        y += kVolumeH + kCardGap;     // Background music volume
        y += kSwitchCardH;            // Load level thumbnails
        return y + kPad;
    }

    void SettingsPage::rebuild(bool toTop) {
        m_volLabel = nullptr;
        m_pulseLabel = nullptr;
        m_opacityLabel = nullptr;
        m_offsetLabel = nullptr;
        m_accountLine = {};
        m_verifyLine = {};
        m_publishLine = {};
        m_verifyItem = nullptr;
        server::setListener(nullptr); // buildAccount sets it again
        float total = kAboutTop + kAboutH + kPad;
        if (m_screen == ScreenAppearance) total = this->appearanceHeight();
        else if (m_screen == ScreenAccount) total = this->accountHeight();
        m_contentH = std::max(total * m_s, m_size.height); // never shorter than the page

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        layer->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});

        if (m_screen == ScreenAppearance) this->buildAppearance();
        else if (m_screen == ScreenAccount) this->buildAccount();
        else this->buildHome();

        if (toTop) {
            m_scroll->scrollToTop();
        } else {
            float minY = std::min(0.f, m_size.height - m_contentH);
            layer->setPositionY(std::clamp(keepY, minY, 0.f));
        }
    }

    // ---- home: category cards -------------------------------------------------------------------------------------
    void SettingsPage::buildHome() {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;

        auto title = lab("Settings", true, 30.f, s, th::pal().textStrong);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({X(kPad), Y(kPad + 15.f)});
        layer->addChild(title, 5);

        auto sub = lab("Pick a category", false, 13.f, s, th::pal().textSub);
        sub->setAnchorPoint({0.f, 0.5f});
        sub->setPosition({X(kPad), Y(kPad + 43.f)});
        layer->addChild(sub, 5);

        for (int i = 0; i < kCategoryCount; i++) {
            auto const& cat = kCategories[i];
            auto sec = makeSec(layer, m_contentH, s, kHomeFirstTop + i * kHomeStride, kHomeCardH, th::pal().panel,
                               th::pal().border);

            auto name = lab(cat.title, true, 18.f, s, th::pal().textHi);
            th::fitWidth(put(sec.node, name, sec.x(24.f), sec.y(30.f)), sec.x(520.f));
            auto desc = lab(cat.desc, false, 13.f, s, th::pal().textSub);
            th::fitWidth(put(sec.node, desc, sec.x(24.f), sec.y(56.f)), sec.x(560.f));

            addChevron(sec.node, {sec.x(sec.w - 30.f), sec.y(kHomeCardH / 2.f)}, 7.f * s, 1.3f * s, th::pal().textMuted, false);
            // the whole card is the button
            auto hit = CCNode::create();
            hit->setContentSize({sec.w * s, kHomeCardH * s});
            addItem(sec, hit, menu_selector(SettingsPage::onOpenCategory), this, sec.w / 2.f, kHomeCardH / 2.f, i);
        }

        // ---- About Atlas ----
        auto const& pal = th::pal();
        auto sec = makeSec(layer, m_contentH, s, kAboutTop, kAboutH, pal.panel, pal.border);
        put(sec.node, lab("About Atlas", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));

        std::string version = fmt::format("Version {}{}", Mod::get()->getVersion().toVString(),
                                          update::testBuild() ? " - TEST BUILD" : "");
        put(sec.node, lab(version, false, 13.f, s, pal.text), sec.x(kInner), sec.y(52.f));

        std::string state;
        ccColor3B stateColor = pal.textSub;
        switch (update::status()) {
            case update::Status::Off: state = "Update checks are off"; break;
            case update::Status::Available:
                state = update::latestText() + " available";
                stateColor = th::blueText();
                break;
            case update::Status::Checking: state = "Checking for updates..."; break;
            case update::Status::UpToDate: state = "Up to date"; break;
            case update::Status::Unknown: state = "Couldn't check for updates"; break;
        }
        put(sec.node, lab(state, false, 13.f, s, stateColor), sec.x(kInner), sec.y(74.f));

        put(sec.node, lab("Check for updates", true, 14.f, s, pal.text), sec.x(kInner), sec.y(108.f));
        addItem(sec, makeSwitch(settings::checkUpdates(), s), menu_selector(SettingsPage::onToggleUpdates), this,
                sec.w - kInner - 26.f, 108.f);

        float bw = 170.f * s, bh = 34.f * s;
        auto bug = CCNode::create();
        bug->setContentSize({bw, bh});
        bug->setAnchorPoint({0.5f, 0.5f});
        bug->addChild(th::accentPanel({bw, bh}, pal.panel), 0);
        auto bugText = lab("Report a bug", true, 13.f, s, pal.text);
        bugText->setPosition({bw / 2.f, bh / 2.f});
        bug->addChild(bugText, 1);
        addItem(sec, bug, menu_selector(SettingsPage::onReportBug), this, kInner + 85.f, 148.f);
    }

    void SettingsPage::updateInfoChanged() {
        if (m_screen == ScreenHome) this->rebuildLater();
    }

    // ---- appearance ---------------------------------------------------------------------------------------------------
    void SettingsPage::buildAppearance() {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        auto const& pal = th::pal();

        // ---- "< Settings" back row ----
        {
            float rw = 150.f * s, rh = kBackH * s;
            auto row = CCNode::create();
            row->setContentSize({rw, rh});
            row->setAnchorPoint({0.f, 0.f});
            row->setPosition({X(kPad), Y(kBackTop + kBackH)});
            layer->addChild(row, 3);
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({rw, rh});
            row->addChild(menu, 2);

            auto spr = CCNode::create();
            spr->setContentSize({rw, rh});
            addChevron(spr, {10.f * s, rh / 2.f}, 7.f * s, 1.3f * s, pal.textSub, true);
            put(spr, lab("Settings", true, 15.f, s, pal.textSub), 26.f * s, rh / 2.f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(SettingsPage::onBackHome));
            btn->setPosition({rw / 2.f, rh / 2.f});
            menu->addChild(btn);
        }

        auto title = lab("Appearance", true, 30.f, s, pal.textStrong);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({X(kPad), Y(88.f)});
        layer->addChild(title, 5);
        auto sub = lab("Colors, light mode, reactive background and music", false, 13.f, s, pal.textSub);
        sub->setAnchorPoint({0.f, 0.5f});
        sub->setPosition({X(kPad), Y(114.f)});
        layer->addChild(sub, 5);

        // ---- full-width red RESET button ----
        {
            float rw = kContentW * s, rh = kResetH * s;
            auto row = CCNode::create();
            row->setContentSize({rw, rh});
            row->setAnchorPoint({0.f, 0.f});
            row->setPosition({X(kPad), Y(kResetTop + kResetH)});
            layer->addChild(row, 3);
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({rw, rh});
            row->addChild(menu, 2);
            // red #DC2626 -> #F87171, white bold text (+ the accent outline every gradient button has)
            auto sprite = th::gradientSpriteColored({rw, rh}, "RESET APPEARANCE SETTINGS", th::kButtonRedFrom, th::kButtonRedTo);
            auto btn = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(SettingsPage::onReset));
            btn->setPosition({rw / 2.f, rh / 2.f});
            menu->addChild(btn);
        }

        float top = kResetTop + kResetH + 16.f;

        // ---- Accent color ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kAccentH, pal.panel, pal.border);
            put(sec.node, lab("Accent color", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            auto desc = lab("Outline of buttons, the selected tab and the gradient buttons", false, 12.f, s, pal.textSub);
            th::fitWidth(put(sec.node, desc, sec.x(kInner), sec.y(48.f)), sec.x(sec.w - 2.f * kInner));

            unsigned current = settings::accent();

            // preview swatch of the colour in use
            auto preview = th::panel({40.f * s, 40.f * s}, th::hex(current), pal.border);
            preview->setPosition({sec.x(kInner), sec.y(80.f + 40.f)});
            sec.node->addChild(preview, 3);

            // six presets
            bool matchesPreset = false;
            for (int i = 0; i < kPresetCount; i++) {
                bool selected = kPresets[i].rgb == current;
                matchesPreset = matchesPreset || selected;
                float sz = 36.f * s;
                auto spr = CCNode::create();
                spr->setContentSize({sz, sz});
                spr->setAnchorPoint({0.5f, 0.5f});
                if (selected) {
                    float ring = 3.f * s;
                    auto outer = th::rounded({sz + 2.f * ring, sz + 2.f * ring}, pal.textHi);
                    outer->setPosition({-ring, -ring});
                    spr->addChild(outer, 0);
                    auto gap = th::rounded({sz + 2.f * (ring - 1.f), sz + 2.f * (ring - 1.f)}, pal.panel);
                    gap->setPosition({-(ring - 1.f), -(ring - 1.f)});
                    spr->addChild(gap, 1);
                }
                spr->addChild(th::panel({sz, sz}, th::hex(kPresets[i].rgb), pal.border), 2);
                addItem(sec, spr, menu_selector(SettingsPage::onPreset), this, 84.f + i * 46.f + 18.f, 100.f, i);
            }

            // Custom colour (outlined; filled when the colour in use is not a preset)
            float cw = 100.f * s, ch = 36.f * s;
            auto custom = CCNode::create();
            custom->setContentSize({cw, ch});
            custom->setAnchorPoint({0.5f, 0.5f});
            custom->addChild(th::accentPanel({cw, ch}, matchesPreset ? pal.panel : pal.panelInner), 0);
            auto ctext = lab("Custom", true, 13.f, s, matchesPreset ? pal.text : pal.textHi);
            ctext->setPosition({cw / 2.f, ch / 2.f});
            custom->addChild(ctext, 1);
            addItem(sec, custom, menu_selector(SettingsPage::onCustomColor), this, 366.f + 50.f, 100.f);

            put(sec.node, lab("In use: " + hexText(current), false, 12.f, s, pal.textHint), sec.x(kInner), sec.y(136.f));
        }
        top += kAccentH + kCardGap;

        // ---- Light mode ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kSwitchCardH, pal.panel, pal.border);
            put(sec.node, lab("Light mode", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("White surfaces and dark text", false, 12.f, s, pal.textSub), sec.x(kInner), sec.y(48.f));
            addItem(sec, makeSwitch(settings::light(), s), menu_selector(SettingsPage::onToggleLight), this,
                    sec.w - kInner - 26.f, kSwitchCardH / 2.f);
        }
        top += kSwitchCardH + kCardGap;

        // ---- Reactive Background ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kSwitchCardH, pal.panel, pal.border);
            put(sec.node, lab("Reactive Background", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Black backdrop whose corner glow pulses with the music's loudness. Dark mode only.", false, 12.f, s, pal.textSub),
                sec.x(kInner), sec.y(48.f));
            addItem(sec, makeSwitch(settings::reactive(), s), menu_selector(SettingsPage::onToggleReactive), this,
                    sec.w - kInner - 26.f, kSwitchCardH / 2.f);
        }
        top += kSwitchCardH + kCardGap;

        // ---- Pulse intensity ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kVolumeH, pal.panel, pal.border);
            put(sec.node, lab("Pulse intensity", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("How bright the corner glow gets at full loudness", false, 12.f, s, pal.textSub), sec.x(kInner),
                sec.y(48.f));
            int pct = settings::pulseIntensity();
            m_pulseLabel = put(sec.node, lab(fmt::format("{}%", pct), true, 16.f, s, pal.textHi), sec.x(sec.w - kInner),
                               sec.y(26.f), 1.f);
            WeakRef<SettingsPage> weak = this;
            auto bar = ui::DragBar::create(sec.x(sec.w - 2.f * kInner), pct / 100.f, m_scroll, [weak](float t) {
                int p = static_cast<int>(std::lround(t * 100.f));
                settings::setPulseIntensity(p); // the running background notices the new revision
                if (auto self = weak.lock()) {
                    if (self->m_pulseLabel) self->m_pulseLabel->setString(fmt::format("{}%", p).c_str());
                }
            });
            bar->setPosition(CCPoint{sec.x(kInner), sec.y(64.f + 16.f)});
            sec.node->addChild(bar, 4);
        }
        top += kVolumeH + kCardGap;

        // ---- Pulse sync offset ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kVolumeH, pal.panel, pal.border);
            put(sec.node, lab("Pulse sync offset", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Shifts the glow earlier (+) or later (-) against the music, -200 to +200 ms", false, 12.f, s,
                              pal.textSub),
                sec.x(kInner), sec.y(48.f));
            int ms = settings::pulseOffsetMs();
            auto text = [](int v) { return fmt::format("{}{} ms", v > 0 ? "+" : "", v); };
            m_offsetLabel = put(sec.node, lab(text(ms), true, 16.f, s, pal.textHi), sec.x(sec.w - kInner), sec.y(26.f), 1.f);
            WeakRef<SettingsPage> weak = this;
            auto bar = ui::DragBar::create(sec.x(sec.w - 2.f * kInner), (ms + settings::kMaxPulseOffset) / (2.f * settings::kMaxPulseOffset),
                                           m_scroll, [weak, text](float t) {
                int v = static_cast<int>(std::lround(t * 2.f * settings::kMaxPulseOffset)) - settings::kMaxPulseOffset;
                if (std::abs(v) <= 4) v = 0; // snap to zero
                settings::setPulseOffsetMs(v);
                if (auto self = weak.lock()) {
                    if (self->m_offsetLabel) self->m_offsetLabel->setString(text(v).c_str());
                }
            });
            bar->setPosition(CCPoint{sec.x(kInner), sec.y(64.f + 16.f)});
            sec.node->addChild(bar, 4);
        }
        top += kVolumeH + kCardGap;

        // ---- Panel opacity ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kVolumeH, pal.panel, pal.border);
            put(sec.node, lab("Panel opacity", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Cards, panels and the sidebar with the reactive background on (20% to 100%)", false, 12.f, s,
                              pal.textSub),
                sec.x(kInner), sec.y(48.f));
            int pct = settings::panelOpacity();
            float span = 100.f - settings::kMinPanelOpacity;
            m_opacityLabel = put(sec.node, lab(fmt::format("{}%", pct), true, 16.f, s, pal.textHi), sec.x(sec.w - kInner),
                                 sec.y(26.f), 1.f);
            WeakRef<SettingsPage> weak = this;
            auto bar = ui::DragBar::create(sec.x(sec.w - 2.f * kInner), (pct - settings::kMinPanelOpacity) / span, m_scroll,
                                           [weak](float t) {
                int p = settings::kMinPanelOpacity + static_cast<int>(std::lround(t * (100.f - settings::kMinPanelOpacity)));
                settings::setPanelOpacity(p);
                th::setPanelAlpha(p / 100.f);
                ui::Surface::setAlphaAll(p / 100.f); // every translucent surface on screen redraws its fill
                if (auto self = weak.lock()) {
                    if (self->m_opacityLabel) self->m_opacityLabel->setString(fmt::format("{}%", p).c_str());
                }
            });
            bar->setPosition(CCPoint{sec.x(kInner), sec.y(64.f + 16.f)});
            sec.node->addChild(bar, 4);
        }
        top += kVolumeH + kCardGap;

        // ---- Swap all BGs with reactive (GD's own menus, hooks/GDBackgrounds) ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kSwitchCardH, pal.panel, pal.border);
            put(sec.node, lab("Swap all BGs with reactive", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            auto desc = lab("Uses the reactive background in GD's menus too. Shops, vaults and the chest room stay the same.",
                            false, 12.f, s, pal.textSub);
            th::fitWidth(put(sec.node, desc, sec.x(kInner), sec.y(48.f)), sec.x(sec.w - 2.f * kInner - 66.f));
            addItem(sec, makeSwitch(settings::swapGdBackgrounds(), s), menu_selector(SettingsPage::onToggleSwapBackgrounds), this,
                    sec.w - kInner - 26.f, kSwitchCardH / 2.f);
        }
        top += kSwitchCardH + kCardGap;

        // ---- Background music ----
        {
            auto mode = settings::musicMode();
            bool custom = mode == settings::MusicMode::Custom;
            float h = kMusicBaseH + (custom ? kMusicFolderH : 0.f);
            auto sec = makeSec(layer, m_contentH, s, top, h, pal.panel, pal.border);
            put(sec.node, lab("Background music", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            auto desc = lab("Plays while any Atlas page is open. GD's menu music comes back when you leave.", false, 12.f,
                            s, pal.textSub);
            th::fitWidth(put(sec.node, desc, sec.x(kInner), sec.y(48.f)), sec.x(sec.w - 2.f * kInner));

            // segmented control: Off / Geometry Dash menu music / Custom folder
            float barW = sec.w - 2.f * kInner, barH = 36.f, inset = 4.f, segH = barH - 2.f * inset;
            auto track = th::panel({barW * s, barH * s}, pal.track, pal.border);
            track->setPosition({sec.x(kInner), sec.y(70.f + barH)});
            sec.node->addChild(track, 2);
            float segW = (barW - 2.f * inset) / 3.f;
            for (int i = 0; i < 3; i++) {
                bool selected = kModes[i].mode == mode;
                auto node = CCNode::create();
                node->setContentSize({segW * s, segH * s});
                node->setAnchorPoint({0.5f, 0.5f});
                if (selected) node->addChild(th::accentOutline({segW * s, segH * s}), 0);
                auto label = lab(kModes[i].name, true, 11.f, s, selected ? pal.heading : pal.textDim);
                th::fitWidth(label, (segW - 8.f) * s);
                label->setPosition({segW * s / 2.f, segH * s / 2.f});
                node->addChild(label, 1);
                addItem(sec, node, menu_selector(SettingsPage::onMode), this, kInner + inset + segW * (i + 0.5f),
                        70.f + barH / 2.f, static_cast<int>(kModes[i].mode));
            }

            if (custom) {
                float rowTop = 70.f + barH + 14.f;
                float bw = 140.f * s, bh = 32.f * s;
                auto choose = CCNode::create();
                choose->setContentSize({bw, bh});
                choose->setAnchorPoint({0.5f, 0.5f});
                choose->addChild(th::accentPanel({bw, bh}, pal.panel), 0);
                auto btext = lab("Choose folder", true, 12.f, s, pal.text);
                btext->setPosition({bw / 2.f, bh / 2.f});
                choose->addChild(btext, 1);
                addItem(sec, choose, menu_selector(SettingsPage::onChooseFolder), this, kInner + 70.f, rowTop + 16.f);

                auto folder = settings::musicFolder();
                auto path = lab(folder.empty() ? "No folder chosen" : shortenPath(folder, 64), false, 12.f, s,
                                folder.empty() ? pal.textFaint : pal.textSub);
                th::fitWidth(put(sec.node, path, sec.x(kInner + 140.f + 14.f), sec.y(rowTop + 16.f)),
                             sec.x(sec.w - 2.f * kInner - 154.f));

                std::string status;
                if (folder.empty()) {
                    status = "Pick a folder with mp3, ogg or wav files. Until then GD's menu music keeps playing.";
                } else {
                    auto count = music::countTracks(folder);
                    status = count == 0
                        ? "No mp3, ogg or wav files in that folder. GD's menu music keeps playing."
                        : fmt::format("{} audio file{} found, played in shuffled order.", count, count == 1 ? "" : "s");
                }
                auto st = lab(status, false, 12.f, s, pal.textHint);
                th::fitWidth(put(sec.node, st, sec.x(kInner), sec.y(rowTop + 32.f + 8.f + 8.f)),
                             sec.x(sec.w - 2.f * kInner));
            }
            top += h + kCardGap;
        }

        // ---- Muffle ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kSwitchCardH, pal.panel, pal.border);
            put(sec.node, lab("Muffle background music", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Low-pass filter: the music sounds as if it came from another room", false, 12.f, s,
                              pal.textSub),
                sec.x(kInner), sec.y(48.f));
            addItem(sec, makeSwitch(settings::muffle(), s), menu_selector(SettingsPage::onToggleMuffle), this,
                    sec.w - kInner - 26.f, kSwitchCardH / 2.f);
        }
        top += kSwitchCardH + kCardGap;

        // ---- Volume ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kVolumeH, pal.panel, pal.border);
            put(sec.node, lab("Background music volume", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Relative to your GD music volume. Your GD setting is never changed.", false, 12.f, s,
                              pal.textSub),
                sec.x(kInner), sec.y(48.f));

            int vol = settings::volume();
            m_volLabel = put(sec.node, lab(fmt::format("{}%", vol), true, 16.f, s, pal.textHi), sec.x(sec.w - kInner),
                             sec.y(26.f), 1.f);

            WeakRef<SettingsPage> weak = this;
            auto bar = ui::DragBar::create(sec.x(sec.w - 2.f * kInner), vol / 100.f, m_scroll, [weak](float t) {
                int pct = static_cast<int>(std::lround(t * 100.f));
                settings::setVolume(pct);
                music::refresh(); // live: only Atlas' music is affected
                if (auto self = weak.lock()) {
                    if (self->m_volLabel) self->m_volLabel->setString(fmt::format("{}%", pct).c_str());
                }
            });
            bar->setPosition(CCPoint{sec.x(kInner), sec.y(64.f + 16.f)});
            sec.node->addChild(bar, 4);
        }
        top += kVolumeH + kCardGap;

        // ---- Load level thumbnails ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kSwitchCardH, pal.panel, pal.border);
            put(sec.node, lab("Load level thumbnails", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Off: Atlas never downloads level images and shows the striped placeholder instead", false, 12.f, s,
                              pal.textSub),
                sec.x(kInner), sec.y(48.f));
            addItem(sec, makeSwitch(settings::thumbnails(), s), menu_selector(SettingsPage::onToggleThumbnails), this,
                    sec.w - kInner - 26.f, kSwitchCardH / 2.f);
        }
    }

    // ---- account ---------------------------------------------------------------------------------------------------------
    namespace {
        constexpr float kAccountCardH = 112.f;
        constexpr float kVisibilityCardH = 150.f;
        constexpr float kPublishingCardH = 196.f;
        constexpr float kDeleteCardH = 148.f;

        struct VisOption {
            char const* name;
            char const* explain;
            settings::Visibility value;
        };
        constexpr VisOption kVisibilities[] = {
            {"Public", "Everyone can see your Atlas profile.", settings::Visibility::Public},
            {"Private", "Only your GD friends can see your full profile. Others see your name and that it's private.",
             settings::Visibility::Private},
            {"Closed", "Nobody can see your profile. Nothing is uploaded except that it's closed.",
             settings::Visibility::Closed},
        };

        // Re-fills a one-line label in place (new text, base scale, fit, colour).
        void setLine(CCLabelBMFont* label, float base, float maxWidth, std::string const& text, ccColor3B color) {
            if (!label) return;
            label->setString(text.empty() ? " " : text.c_str());
            label->setScale(base);
            label->setColor(color);
            th::fitWidth(label, maxWidth);
        }

        ccColor3B okColor() { return th::hex(0x4ADE80); }

        // Greys a whole card out (used while no GD account is logged in; such cards get no buttons at all).
        void dimCard(Sec& sec) {
            auto dim = CCDrawNode::create();
            CCPoint v[4] = {{0.f, 0.f}, {sec.w * sec.s, 0.f}, {sec.w * sec.s, sec.h * sec.s}, {0.f, sec.h * sec.s}};
            dim->drawPolygon(v, 4, th::pm(0x000000, 0.5f), 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
            sec.node->addChild(dim, 30);
        }
    }

    float SettingsPage::accountHeight() const {
        float y = 150.f;
        y += kAccountCardH + kCardGap;
        y += kVisibilityCardH + kCardGap;
        y += kPublishingCardH + kCardGap;
        y += kDeleteCardH;
        return y + kPad;
    }

    void SettingsPage::updateAccountLabels() {
        auto const& pal = th::pal();
        bool in = server::loggedIn();
        if (m_accountLine.label) {
            setLine(m_accountLine.label, m_accountLine.baseScale, m_accountLine.maxWidth,
                    in ? "Signed in as " + server::accountName() : "Log in to GD to use your online profile", pal.textHi);
        }
        bool verified = server::verified();
        bool verifying = server::verifying();
        if (m_verifyLine.label) {
            std::string text;
            ccColor3B col = pal.textSub;
            if (!in) text = "";
            else if (verifying) {
                text = server::verifyText();
            } else if (verified) {
                text = "Verified with Argon";
                col = okColor();
            } else if (!server::verifyText().empty()) { // the last "Verify now" failed
                text = server::verifyText();
                if (server::verifyIsError()) col = th::redText();
            } else {
                text = "Not verified yet";
            }
            setLine(m_verifyLine.label, m_verifyLine.baseScale, m_verifyLine.maxWidth, text, col);
        }
        if (m_verifyItem) {
            bool show = in && !verified && !verifying;
            m_verifyItem->setVisible(show);
            m_verifyItem->setEnabled(show);
        }
        if (m_publishLine.label) {
            setLine(m_publishLine.label, m_publishLine.baseScale, m_publishLine.maxWidth, server::statusText(),
                    server::statusIsError() ? th::redText() : pal.textSub);
        }
        // Deleting turns auto-publish off: redraw the switch (deferred one frame, the listener may run inside a callback).
        if (settings::autoPublishActive() != m_shownAutoPublish) this->rebuildLater();
    }

    void SettingsPage::buildAccount() {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        auto const& pal = th::pal();
        WeakRef<SettingsPage> weak = this;
        bool in = server::loggedIn();

        // ---- "< Settings" back row ----
        {
            float rw = 150.f * s, rh = kBackH * s;
            auto row = CCNode::create();
            row->setContentSize({rw, rh});
            row->setAnchorPoint({0.f, 0.f});
            row->setPosition({X(kPad), Y(kBackTop + kBackH)});
            layer->addChild(row, 3);
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({rw, rh});
            row->addChild(menu, 2);

            auto spr = CCNode::create();
            spr->setContentSize({rw, rh});
            addChevron(spr, {10.f * s, rh / 2.f}, 7.f * s, 1.3f * s, pal.textSub, true);
            put(spr, lab("Settings", true, 15.f, s, pal.textSub), 26.f * s, rh / 2.f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(SettingsPage::onBackHome));
            btn->setPosition({rw / 2.f, rh / 2.f});
            menu->addChild(btn);
        }

        auto title = lab("Account", true, 30.f, s, pal.textStrong);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({X(kPad), Y(88.f)});
        layer->addChild(title, 5);
        auto sub = lab("Your online profile: who can see it and when it is published", false, 13.f, s, pal.textSub);
        sub->setAnchorPoint({0.f, 0.5f});
        sub->setPosition({X(kPad), Y(114.f)});
        layer->addChild(sub, 5);

        float top = 150.f;
        float innerW = kContentW - 2.f * kInner;

        // ---- Account ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kAccountCardH, pal.panel, pal.border);
            put(sec.node, lab("Account", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));

            float btnW = 150.f;
            float textW = innerW - btnW - 16.f;
            m_accountLine.label = put(sec.node, lab(" ", true, 14.f, s, pal.textHi), sec.x(kInner), sec.y(60.f));
            m_accountLine.baseScale = m_accountLine.label->getScale();
            m_accountLine.maxWidth = sec.x(textW);
            m_verifyLine.label = put(sec.node, lab(" ", false, 13.f, s, pal.textSub), sec.x(kInner), sec.y(86.f));
            m_verifyLine.baseScale = m_verifyLine.label->getScale();
            m_verifyLine.maxWidth = sec.x(textW);

            if (in) {
                auto verify = th::gradientSprite({btnW * s, 36.f * s}, "Verify now");
                m_verifyItem = addItem(sec, verify, menu_selector(SettingsPage::onVerify), this,
                                       sec.w - kInner - btnW / 2.f, 68.f);
            }
        }
        top += kAccountCardH + kCardGap;

        // ---- Profile visibility ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kVisibilityCardH, pal.panel, pal.border);
            put(sec.node, lab("Profile visibility", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            put(sec.node, lab("Who can see the profile you publish to Atlas", false, 12.f, s, pal.textSub), sec.x(kInner),
                sec.y(48.f));

            auto current = settings::visibility();
            float barW = sec.w - 2.f * kInner, barH = 36.f, inset = 4.f, segH = barH - 2.f * inset;
            auto track = th::panel({barW * s, barH * s}, pal.track, pal.border);
            track->setPosition({sec.x(kInner), sec.y(70.f + barH)});
            sec.node->addChild(track, 2);
            float segW = (barW - 2.f * inset) / 3.f;
            for (int i = 0; i < 3; i++) {
                bool selected = kVisibilities[i].value == current;
                auto node = CCNode::create();
                node->setContentSize({segW * s, segH * s});
                node->setAnchorPoint({0.5f, 0.5f});
                if (selected) node->addChild(th::accentOutline({segW * s, segH * s}), 0);
                auto label = lab(kVisibilities[i].name, true, 12.f, s, selected ? pal.heading : pal.textDim);
                th::fitWidth(label, (segW - 8.f) * s);
                label->setPosition({segW * s / 2.f, segH * s / 2.f});
                node->addChild(label, 1);
                if (in) {
                    addItem(sec, node, menu_selector(SettingsPage::onVisibility), this, kInner + inset + segW * (i + 0.5f),
                            70.f + barH / 2.f, static_cast<int>(kVisibilities[i].value));
                } else {
                    node->setPosition({sec.x(kInner + inset + segW * (i + 0.5f)), sec.y(70.f + barH / 2.f)});
                    sec.node->addChild(node, 3);
                }
            }
            int sel = static_cast<int>(current);
            auto explain = lab(kVisibilities[sel].explain, false, 12.f, s, pal.textHint);
            th::fitWidth(put(sec.node, explain, sec.x(kInner), sec.y(70.f + barH + 22.f)), sec.x(innerW));
            if (!in) dimCard(sec);
        }
        top += kVisibilityCardH + kCardGap;

        // ---- Publishing ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kPublishingCardH, pal.panel, pal.border);
            put(sec.node, lab("Publishing", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            bool agreed = settings::publishConsent() == settings::Consent::Yes;
            auto desc = lab(agreed ? "Atlas can publish your profile for you whenever something changes."
                                   : "Nothing is uploaded until you press Publish now or turn Auto-publish on.",
                            false, 12.f, s, pal.textSub);
            th::fitWidth(put(sec.node, desc, sec.x(kInner), sec.y(48.f)), sec.x(innerW));

            put(sec.node, lab("Auto-publish", true, 14.f, s, pal.text), sec.x(kInner), sec.y(88.f));
            m_shownAutoPublish = settings::autoPublishActive();
            auto sw = makeSwitch(m_shownAutoPublish, s);
            if (in) {
                addItem(sec, sw, menu_selector(SettingsPage::onToggleAutoPublish), this, sec.w - kInner - 26.f, 88.f);
            } else {
                sw->setPosition({sec.x(sec.w - kInner - 26.f), sec.y(88.f)});
                sec.node->addChild(sw, 3);
            }

            float pubW = 190.f, bh = 38.f, by = 138.f;
            if (in) {
                auto pub = th::gradientSprite({pubW * s, bh * s}, "Publish now");
                addItem(sec, pub, menu_selector(SettingsPage::onPublish), this, kInner + pubW / 2.f, by);
            }
            m_publishLine.label = put(sec.node, lab(" ", false, 13.f, s, pal.textSub), sec.x(kInner), sec.y(176.f));
            m_publishLine.baseScale = m_publishLine.label->getScale();
            m_publishLine.maxWidth = sec.x(innerW);
            if (!in) dimCard(sec);
        }
        top += kPublishingCardH + kCardGap;

        // ---- Delete online profile ----
        {
            auto sec = makeSec(layer, m_contentH, s, top, kDeleteCardH, pal.panel, pal.border);
            put(sec.node, lab("Delete online profile", true, 16.f, s, pal.textHi), sec.x(kInner), sec.y(26.f));
            auto desc = lab("Removes your published profile from the Atlas server and turns Auto-publish off.",
                            false, 12.f, s, pal.textSub);
            th::fitWidth(put(sec.node, desc, sec.x(kInner), sec.y(48.f)), sec.x(innerW));
            if (in) {
                float remW = 270.f, bh = 38.f;
                auto rem = th::gradientSpriteColored({remW * s, bh * s}, "Delete my online profile", th::kButtonRedFrom, th::kButtonRedTo);
                addItem(sec, rem, menu_selector(SettingsPage::onDeleteProfile), this, kInner + remW / 2.f, 98.f);
            }
            if (!in) dimCard(sec);
        }

        // Live status lines.
        server::setListener([weak] {
            if (auto self = weak.lock()) self->updateAccountLabels();
        });
        this->updateAccountLabels();
    }


    // ---- callbacks ----------------------------------------------------------------------------------------------------
    void SettingsPage::onOpenCategory(CCObject* sender) {
        int i = static_cast<CCNode*>(sender)->getTag();
        if (i == 0) this->setScreen(ScreenAppearance);
        else if (i == 1) this->setScreen(ScreenAccount);
    }

    void SettingsPage::onVerify(CCObject*) {
        // Hide the pressed button right away (verifyNow sets "verifying", the listener updates the labels).
        geode::queueInMainThread([] { server::verifyNow(); });
    }

    void SettingsPage::onVisibility(CCObject* sender) {
        int v = static_cast<CCNode*>(sender)->getTag();
        if (v < 0 || v > 2) return;
        auto vis = static_cast<settings::Visibility>(v);
        if (vis == settings::visibility()) return;
        settings::setVisibility(vis);
        this->rebuildLater(); // the segmented control redraws one frame later
        geode::queueInMainThread([] { server::visibilityChanged(); }); // deferred; the publish itself is throttled
    }

    void SettingsPage::onToggleAutoPublish(CCObject*) {
        bool on = !settings::autoPublishActive();
        if (on) settings::setPublishConsent(true); // turning it on is agreeing to publish
        settings::setAutoPublish(on);
        this->rebuildLater();
        if (on) geode::queueInMainThread([] { server::autoPublish(); }); // publishes only when something changed
    }

    void SettingsPage::onPublish(CCObject*) {
        server::publish();
    }

    void SettingsPage::onDeleteProfile(CCObject*) {
        createQuickPopup(
            "Delete online profile",
            "Delete your Atlas profile from the server?\nOther players will no longer see it, and auto-publish will be turned off.",
            "Cancel", "Delete",
            [](FLAlertLayer*, bool yes) {
                if (yes) server::removeMine();
            }
        );
    }

    void SettingsPage::onBackHome(CCObject*) {
        this->setScreen(ScreenHome);
    }

    void SettingsPage::applyAccent(unsigned rgb) {
        settings::setAccent(rgb);
        th::setAccent(th::hex(rgb));
        if (m_onTheme) m_onTheme(); // the scene rebuilds itself one frame later
    }

    void SettingsPage::onPreset(CCObject* sender) {
        int i = static_cast<CCNode*>(sender)->getTag();
        if (i < 0 || i >= kPresetCount) return;
        this->applyAccent(kPresets[i].rgb);
    }

    void SettingsPage::onCustomColor(CCObject*) {
        auto popup = ColorPickPopup::create(th::rawAccent());
        if (!popup) return;
        WeakRef<SettingsPage> weak = this;
        popup->setCallback([weak](ccColor4B const& c) {
            unsigned rgb = (static_cast<unsigned>(c.r) << 16) | (static_cast<unsigned>(c.g) << 8) | static_cast<unsigned>(c.b);
            if (auto self = weak.lock()) self->applyAccent(rgb);
            else settings::setAccent(rgb);
        });
        popup->show();
    }

    void SettingsPage::onToggleLight(CCObject*) {
        bool light = !settings::light();
        settings::setLight(light);
        th::setLight(light);
        if (m_onTheme) m_onTheme();
    }

    void SettingsPage::onToggleReactive(CCObject*) {
        settings::setReactive(!settings::reactive());
        if (m_onTheme) m_onTheme(); // surfaces change from translucent to opaque (or back): the scene rebuilds itself
    }

    void SettingsPage::onToggleSwapBackgrounds(CCObject*) {
        settings::setSwapGdBackgrounds(!settings::swapGdBackgrounds());
        gdbg::refresh();
        this->rebuildLater();
    }

    void SettingsPage::onMode(CCObject* sender) {
        int v = static_cast<CCNode*>(sender)->getTag();
        if (v < 0 || v > 2) return;
        settings::setMusicMode(static_cast<settings::MusicMode>(v));
        music::refresh();
        this->rebuildLater();
    }

    void SettingsPage::onChooseFolder(CCObject*) {
        // Native Windows folder dialog (blocks until closed, like Mythril Recorder's file picker).
        auto picked = platform::pickFolder(settings::musicFolder());
        if (picked) {
            settings::setMusicFolder(*picked);
            music::refresh();
        }
        this->rebuildLater();
    }

    void SettingsPage::onToggleMuffle(CCObject*) {
        settings::setMuffle(!settings::muffle());
        music::refresh();
        this->rebuildLater();
    }

    void SettingsPage::onToggleThumbnails(CCObject*) {
        settings::setThumbnails(!settings::thumbnails());
        this->rebuildLater(); // the switch is redrawn; Atlas pages read the setting whenever they are built
    }

    void SettingsPage::onToggleUpdates(CCObject*) {
        settings::setCheckUpdates(!settings::checkUpdates());
        update::settingChanged(); // starts a due check and updates the "Update Atlas" button
        this->rebuildLater();
    }

    void SettingsPage::onReportBug(CCObject*) {
        update::openBugReportPage();
    }

    void SettingsPage::onReset(CCObject*) {
        WeakRef<SettingsPage> weak = this;
        createQuickPopup(
            "Reset appearance",
            "Put <cy>every</c> appearance setting back to its default?\n"
            "(accent color, light mode, reactive backgrounds, the background music options and level thumbnails)",
            "Cancel", "Reset",
            [weak](FLAlertLayer*, bool yes) {
                if (!yes) return;
                settings::resetAppearance();
                gdbg::refresh();
                th::setLight(settings::light());
                th::setAccent(th::hex(settings::accent()));
                music::refresh(); // mode, folder, muffle and volume apply immediately
                if (auto self = weak.lock()) {
                    if (self->m_onTheme) self->m_onTheme();
                }
            }
        );
    }
}
