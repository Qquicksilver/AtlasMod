#include "GoalsPage.hpp"
#include "LevelOpener.hpp"
#include "LevelSearchPopup.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "../data/Settings.hpp"
#include "../data/GDDL.hpp"
#include "../data/HardestCheck.hpp"
#include "../data/LevelNames.hpp"
#include "../data/ProfileService.hpp"
#include "../data/Skills.hpp"
#include "../data/Text.hpp"

#include <Geode/utils/base64.hpp>
#include <algorithm>
#include <vector>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // ---- constants (1080-wide design space, multiplied by s = pageWidth / 1080) ---------
    namespace {
        constexpr float kDesignW = 1080.f;
        constexpr float kPad = 32.f;
        constexpr float kContentW = kDesignW - 2.f * kPad; // 1016
        constexpr float kGap = 24.f;
        constexpr float kHeaderH = 54.f;

        constexpr float kTargetH = 399.f;
        constexpr float kTargetEmptyH = 210.f;
        constexpr float kCurrentH = 238.f;
        constexpr float kCurrentEmptyH = 96.f;
        constexpr float kSetH = 316.f;
        constexpr float kSetNextLineH = 24.f;
        constexpr float kPastRowH = 46.f;
        constexpr float kPastRowGap = 12.f;
        constexpr float kPastEmptyH = 110.f;

        constexpr float kLine = 1.2f; // design sizes are CSS-like font sizes; labelPx wants a line height
        constexpr char const* kSep = " - ";

        // ---- small helpers -------------------------------------------------------------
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

        // Dark box with diagonal stripes (behind thumbnails, shown while loading / on failure).
        CCNode* thumbPlaceholder(CCSize size, float s) {
            auto node = CCNode::create();
            node->setContentSize(size);
            node->setAnchorPoint({0.f, 0.f});
            node->addChild(th::rect(size, th::pal().inset), 0);

            auto draw = CCDrawNode::create();
            float w = size.width, h = size.height;
            float step = 12.f * s;
            for (float k = -h; k < w; k += step) {
                float x0 = k, y0 = 0.f, x1 = k + h, y1 = h;
                if (x0 < 0.f) { y0 = -x0; x0 = 0.f; }
                if (x1 > w) { y1 = h - (x1 - w); x1 = w; }
                if (x0 >= w || y1 <= 0.f || y0 >= h) continue;
                draw->drawSegment({x0, y0}, {x1, y1}, std::max(0.4f, 0.5f * s), th::c4f(th::pal().stripe));
            }
            node->addChild(draw, 1);
            return node;
        }

        // Placeholder + LazySprite (levelthumbs, same URL as the Advisor) in a node of exactly `size`.
        CCNode* levelThumb(int levelID, CCSize size, float s) {
            auto node = CCNode::create();
            node->setContentSize(size);
            node->setAnchorPoint({0.f, 0.f});
            node->addChild(thumbPlaceholder(size, s), 0);
            if (settings::thumbnails()) { // setting off: stripes only, nothing is requested
                auto thumb = LazySprite::create(size, false);
                thumb->setAutoResize(true);
                thumb->setPosition({size.width / 2.f, size.height / 2.f});
                thumb->loadFromUrl(fmt::format("https://levelthumbs.prevter.me/thumbnail/{}/small", levelID));
                node->addChild(thumb, 1);
            }
            return node;
        }

        // Status pill: highlighted (accent outline) or plain (grey outline, dim text). Anchored bottom-left.
        CCNode* makePill(std::string const& text, bool light, float s, ccColor3B outlineFill) {
            auto l = lab(text, true, 10.f, s, light ? th::pal().heading : th::pal().textDim);
            float h = 20.f * s;
            float w = labW(l) + 20.f * s;
            auto node = CCNode::create();
            node->setContentSize({w, h});
            node->setAnchorPoint({0.f, 0.f});
            if (light) node->addChild(th::accentOutline({w, h}), 0);
            else node->addChild(th::panel({w, h}, outlineFill, th::pal().borderStrong), 0);
            l->setPosition({w / 2.f, h / 2.f});
            node->addChild(l, 1);
            return node;
        }

        // Outlined button sprite (panel fill, accent border).
        CCNode* outlineButton(std::string const& text, float w, float h, float px, float s) {
            auto node = CCNode::create();
            node->setContentSize({w * s, h * s});
            node->addChild(th::panel({w * s, h * s}, th::pal().panel, th::accent()), 0);
            auto l = lab(text, true, px, s, th::pal().text);
            th::fitWidth(l, (w - 12.f) * s);
            l->setPosition({w * s / 2.f, h * s / 2.f});
            node->addChild(l, 1);
            return node;
        }

        // Rounded progress bar (palette fillA -> fillB).
        void addBar(CCNode* parent, float x, float y, float w, float h, float frac) {
            auto track = th::panel({w, h}, th::pal().track, th::pal().borderSoft);
            track->setPosition({x, y});
            parent->addChild(track, 1);
            frac = std::clamp(frac, 0.f, 1.f);
            if (frac <= 0.f) return;
            float innerH = h - 2.f;
            float fw = std::max((w - 2.f) * frac, innerH); // never narrower than tall, so the corners stay round
            auto fill = th::gradientFill({fw, innerH}, th::pal().fillA, th::pal().fillB);
            fill->setPosition({x + 1.f, y + 1.f});
            parent->addChild(fill, 2);
        }

        // One panel inside the scroll content. Coordinates inside are design units measured from the panel's top-left.
        struct Sec {
            CCNode* node = nullptr;
            CCMenu* menu = nullptr;
            float w = 0.f, h = 0.f, s = 1.f;
            float x(float v) const { return v * s; }
            float y(float top) const { return (h - top) * s; }
        };

        Sec makeSec(CCNode* layer, float contentH, float s, float top, float h) {
            Sec sec;
            sec.w = kContentW;
            sec.h = h;
            sec.s = s;
            sec.node = th::panel({kContentW * s, h * s});
            sec.node->setPosition({kPad * s, contentH - (top + h) * s});
            layer->addChild(sec.node, 3);
            sec.menu = ui::ScrollMenu::create();
            sec.menu->setPosition({0.f, 0.f});
            sec.menu->setContentSize(sec.node->getContentSize());
            sec.node->addChild(sec.menu, 6);
            return sec;
        }

        CCMenuItemSpriteExtra* addItem(Sec& sec, CCMenuItemSpriteExtra* item, float cx, float topCenter, int tag = 0) {
            item->setPosition({sec.x(cx), sec.y(topCenter)});
            item->setTag(tag);
            sec.menu->addChild(item);
            return item;
        }

        // GD stores the level description base64 (URL-safe alphabet) encoded. Plain text (it contains spaces,
        // base64 never does) or undecodable text is shown as it is.
        std::string decodeDescription(std::string const& raw) {
            if (raw.empty() || raw.find(' ') != std::string::npos) return raw;
            auto decoded = utils::base64::decodeString(raw, utils::base64::Base64Variant::Url);
            if (decoded.isOk() && !decoded.unwrap().empty()) return decoded.unwrap();
            return raw;
        }

        // Word-wraps by measuring each line ourselves (CCLabelBMFont's own width wrapping does not wrap
        // reliably in GD), so long descriptions stay inside the column. Lines are joined with '\n'; anything
        // past maxLines is cut with "...". A single word wider than the column is broken by characters.
        CCLabelBMFont* wrappedLabel(std::string text, float px, float s, float width, ccColor3B color, int maxLines) {
            float lh = th::lineHeight(th::fontText());
            float scale = px * kLine * s * th::capFactor(th::fontText()) / lh;
            float maxW = width * s / scale; // available width in unscaled font units

            auto measure = CCLabelBMFont::create("", th::fontText());
            auto widthOf = [&](std::string const& str) {
                measure->setString(str.c_str());
                return measure->getContentSize().width;
            };

            // split on whitespace (GD descriptions are usually one line)
            std::vector<std::string> words;
            std::string cur;
            for (char c : text) {
                if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
                    if (!cur.empty()) words.push_back(cur);
                    cur.clear();
                } else {
                    cur += c;
                }
            }
            if (!cur.empty()) words.push_back(cur);

            std::vector<std::string> lines;
            std::string line;
            bool truncated = false;
            for (size_t i = 0; i < words.size(); i++) {
                std::string word = words[i];
                // break words that are wider than a whole line
                while (widthOf(word) > maxW && word.size() > 1) {
                    size_t n = word.size();
                    while (n > 1 && widthOf(word.substr(0, n)) > maxW) n--;
                    if (!line.empty()) { lines.push_back(line); line.clear(); }
                    lines.push_back(word.substr(0, n));
                    word = word.substr(n);
                }
                std::string candidate = line.empty() ? word : line + " " + word;
                if (widthOf(candidate) <= maxW) {
                    line = candidate;
                } else {
                    lines.push_back(line);
                    line = word;
                }
                if (static_cast<int>(lines.size()) >= maxLines) { truncated = true; break; }
            }
            if (!truncated && !line.empty()) lines.push_back(line);
            if (static_cast<int>(lines.size()) > maxLines) { lines.resize(maxLines); truncated = true; }

            if (truncated && !lines.empty()) {
                std::string& last = lines.back();
                while (!last.empty() && widthOf(last + "...") > maxW) last.pop_back();
                last += "...";
            }

            std::string joined;
            for (size_t i = 0; i < lines.size(); i++) {
                if (i) joined += "\n";
                joined += lines[i];
            }
            if (joined.empty()) joined = " ";

            auto l = CCLabelBMFont::create(joined.c_str(), th::fontText());
            l->setAlignment(kCCTextAlignmentLeft);
            l->setScale(scale);
            l->setColor(color);
            return l;
        }

        // GDDL tier ranges (Geode-GDDLIntegration Values.h:10-14) -> GJDifficulty demon value, used when the
        // level itself is not available yet.
        int difficultyForTier(int tier) {
            if (tier <= 0) return 0;
            if (tier <= 5) return 7;
            if (tier <= 10) return 8;
            if (tier <= 15) return 6;
            if (tier <= 20) return 9;
            return 10;
        }

        std::string daysLeftText(int days) {
            if (days <= 0) return "Last day";
            return fmt::format("{} {} left", days, days == 1 ? "day" : "days");
        }
    }

    // ---- lifecycle ----------------------------------------------------------------------
    GoalsPage* GoalsPage::create(CCSize size, float unit) {
        auto ret = new GoalsPage();
        if (ret->init(size, unit)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool GoalsPage::init(CCSize size, float unit) {
        if (!CCNode::init()) return false;
        (void)unit;
        m_size = size;
        m_s = size.width / kDesignW;
        m_contentH = size.height;
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        this->addChild(th::pageBackground(size), 0);

        // Scroll view + scrollbar (anchor {0,0} so the position is the bottom-left corner), mouse wheel built in.
        m_scroll = ui::makeScroll(this, size, {0.f, 0.f}, 1, 4.f);

        // Tier scan of the player's demons (shared with the Advisor / Profile). The listener only holds a WeakRef.
        // requestLookups() (called from rebuild) waits until that scan is idle, then fetches the remaining tiers of
        // NEW completions sequentially.
        WeakRef<GoalsPage> weak = this;
        skills::scan([weak] {
            if (auto self = weak.lock()) self->rebuild(false);
        });
        this->rebuild(true);
        // Names GD's save no longer has: the hardest demon shown here and the levels of achieved goals.
        std::vector<int> nameless;
        if (m_sum.hardestID > 0 && m_sum.hardestName.empty()) nameless.push_back(m_sum.hardestID);
        for (auto const& g : goals::load()) {
            if (g.completed && g.completedLevelName.empty() && g.completedLevelID > 0) nameless.push_back(g.completedLevelID);
        }
        levelnames::resolve(nameless, [weak] {
            if (auto self = weak.lock()) self->rebuild(false);
        });
        return true;
    }

    void GoalsPage::rebuildLater() {
        // Used from button callbacks: rebuilding removes the pressed button, so wait one frame.
        WeakRef<GoalsPage> weak = this;
        geode::queueInMainThread([weak] {
            if (auto self = weak.lock()) self->rebuild(false);
        });
    }

    GoalsPage::TargetView GoalsPage::targetView() {
        TargetView t;
        t.id = goals::targetID();
        if (t.id <= 0) return t;
        t.name = goals::targetName();

        auto glm = GameLevelManager::sharedState();
        GJGameLevel* level = glm ? glm->getSavedLevel(t.id) : nullptr;
        if (!level || level->m_levelName.empty()) level = m_targetLevel.data();
        if (level && level->m_levelID.value() != t.id) level = nullptr;

        if (level) {
            t.haveLevel = true;
            std::string name = text::sanitize(std::string(level->m_levelName.c_str()), false);
            if (!name.empty()) {
                t.name = name;
                if (name != goals::targetName()) goals::setTarget(t.id, name);
            }
            t.desc = text::sanitize(decodeDescription(std::string(level->m_levelDesc.c_str())));
            bool demon = level->m_demon.value() > 0 || level->m_stars.value() == 10;
            if (demon) {
                int dd = level->m_demonDifficulty; // same mapping as profile::localDemons (GDDL mod LevelInfoLayer.cpp:152)
                t.difficulty = dd == 0 ? 6 : dd + 4;
            }
            t.attempts = level->m_attempts.value();
            t.normal = level->m_normalPercent.value();
            t.practice = level->m_practicePercent;
            t.played = t.attempts > 0 || t.normal > 0 || t.practice > 0;
        } else if (m_targetRequested != t.id) {
            // GD does not have the level: download it (LevelDownloadDelegate, same helper the Play buttons use).
            m_targetRequested = t.id;
            m_targetPending = t.id;
            WeakRef<GoalsPage> weak = this;
            int id = t.id;
            levels::download(id, [weak, id](GJGameLevel* level) {
                auto self = weak.lock();
                if (!self) return;
                if (self->m_targetPending == id) self->m_targetPending = 0;
                if (level && goals::targetID() == id) self->m_targetLevel = level;
                self->rebuild(false);
            });
            t.loading = true;
        } else {
            t.loading = m_targetPending == t.id; // a failed download is not retried until the target changes
        }

        auto tiers = gddl::cachedTiers();
        if (auto it = tiers.find(t.id); it != tiers.end()) {
            t.tier = it->second;
        } else if (m_tierRequested.insert(t.id).second) {
            WeakRef<GoalsPage> weak = this;
            gddl::fetchTier(t.id, [weak](bool) {
                if (auto self = weak.lock()) self->rebuild(false);
            });
        }
        return t;
    }

    void GoalsPage::rebuild(bool firstBuild) {
        // ---- data ----
        m_today = goals::today();
        m_sum = goals::evaluate();
        auto all = goals::load();
        goals::Goal const* current = nullptr;
        goals::Goal const* next = nullptr;
        std::vector<goals::Goal> past;
        for (auto const& g : all) {
            if (g.year == m_today.year) current = &g;
            else if (g.year == m_today.year + 1) next = &g;
            else if (g.year < m_today.year) past.push_back(g);
        }
        std::sort(past.begin(), past.end(), [](auto const& a, auto const& b) { return a.year > b.year; });
        if (m_editing && (!current || current->completed)) m_editing = false;

        if (!current || m_editing) m_mode = SetMode::Current;
        else if (m_today.month == 12) m_mode = SetMode::Next;
        else m_mode = SetMode::None;
        m_setYear = m_mode == SetMode::Next ? m_today.year + 1 : m_today.year;

        if (m_pickTierAuto) {
            m_pickTier = m_sum.hardestTier > 0 ? std::min(goals::kMaxTier, m_sum.hardestTier + 2) : 1;
        }

        auto target = this->targetView();

        // ---- layout (design units) ----
        float targetH = target.id > 0 ? kTargetH : kTargetEmptyH;
        float currentH = current ? kCurrentH : kCurrentEmptyH;
        bool nextLine = m_mode == SetMode::Next && next;
        float setH = m_mode == SetMode::None ? 0.f : kSetH + (nextLine ? kSetNextLineH : 0.f);
        float pastH = past.empty()
            ? kPastEmptyH
            : 22.f + 24.f + 12.f + past.size() * kPastRowH + (past.size() - 1) * kPastRowGap + 22.f;

        float total = kPad + kHeaderH + kGap + targetH + kGap + currentH + kGap;
        if (setH > 0.f) total += setH + kGap;
        total += pastH + kPad;
        m_contentH = std::max(total * m_s, m_size.height);

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        layer->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});

        this->addHeader();
        float y = kPad + kHeaderH + kGap;
        this->addTarget(y, targetH, target);
        y += targetH + kGap;
        this->addCurrent(y, currentH, current);
        y += currentH + kGap;
        if (setH > 0.f) {
            this->addSetPanel(y, setH, m_setYear, next);
            y += setH + kGap;
        }
        this->addPast(y, pastH, past);

        if (firstBuild) {
            m_scroll->scrollToTop();
        } else {
            // keep the scroll position while data trickles in (clamped: the content height may have changed)
            float minY = std::min(0.f, m_size.height - m_contentH);
            layer->setPositionY(std::clamp(keepY, minY, 0.f));
        }

        this->requestLookups();
    }

    void GoalsPage::requestLookups() {
        // Tiers of NEW completions that GDDL was not asked about yet. Waits for the shared scan to go idle (it
        // notifies again when it finishes, which rebuilds the page and gets us back here), then one request at a time.
        if (m_sum.pendingIDs.empty() || m_fetching || m_fetchTried || skills::scanning()) return;
        m_fetching = true;
        m_fetchTried = true;
        WeakRef<GoalsPage> weak = this;
        gddl::fetchMissing(
            m_sum.pendingIDs,
            [weak] {
                if (auto self = weak.lock()) self->rebuild(false);
            },
            [weak] {
                auto self = weak.lock();
                if (!self) return;
                self->m_fetching = false;
                self->rebuild(false);
            }
        );
    }

    // ---- header -----------------------------------------------------------------------------
    void GoalsPage::addHeader() {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;

        auto title = lab("Goals", true, 30.f, s, th::pal().textStrong);
        put(layer, title, X(kPad), Y(kPad + 15.f), 0.f, 5);

        auto sub = lab(fmt::format("One level goal per year{}missing it never takes anything away", kSep), false, 13.f, s, th::pal().textSub);
        put(layer, sub, X(kPad), Y(kPad + 43.f), 0.f, 5);

        auto hint = lab("Checked automatically from your save and GDDL tiers", false, 12.f, s, th::pal().textHint);
        put(layer, hint, X(kDesignW - kPad), Y(kPad + 43.f), 1.f, 5);
    }

    // ---- target level ---------------------------------------------------------------------
    void GoalsPage::addTarget(float top, float h, TargetView const& t) {
        float s = m_s;
        auto sec = makeSec(m_scroll->m_contentLayer, m_contentH, s, top, h);
        auto panel = sec.node;

        put(panel, lab("Target Level:", true, 28.f, s, th::pal().textStrong), sec.x(26.f), sec.y(41.f));

        if (t.id <= 0) {
            put(panel, lab("No target level yet", true, 20.f, s, th::pal().textHi), sec.x(sec.w / 2.f), sec.y(104.f), 0.5f);
            put(panel, lab("Pick the level you are working towards", false, 13.f, s, th::pal().textSub),
                sec.x(sec.w / 2.f), sec.y(132.f), 0.5f);
            auto btn = th::gradientButton({240.f * s, 44.f * s}, "Choose a target", this, menu_selector(GoalsPage::onChangeTarget));
            addItem(sec, btn, sec.w / 2.f, 170.f);
            return;
        }

        // chip + "POSSIBLE HARDEST": the level's difficulty, else from its tier
        int diff = t.difficulty > 0 ? t.difficulty : difficultyForTier(t.tier);

        // Tag (cached data only) in the card's top-right corner; "Change target" moves left of it.
        float tagRoom = 0.f;
        if (hardest::check(t.id, diff) == hardest::Verdict::PossibleHardest) {
            float tagW = th::cornerTag(panel, {sec.w * s, sec.h * s}, 8.f * s, s, 220.f * s);
            tagRoom = tagW / s - 18.f + 10.f; // the button's normal right margin is 26, the tag's is 8
        }

        auto change = CCMenuItemSpriteExtra::create(outlineButton("Change target", 124.f, 34.f, 12.f, s), this,
                                                    menu_selector(GoalsPage::onChangeTarget));
        addItem(sec, change, sec.w - 26.f - 62.f - tagRoom, 41.f);

        // thumbnail 400x225 (16:9)
        float tw = 400.f, th_ = 225.f, bodyTop = 76.f;
        auto thumb = levelThumb(t.id, {tw * s, th_ * s}, s);
        thumb->setPosition({sec.x(26.f), sec.y(bodyTop + th_)});
        panel->addChild(thumb, 2);

        float colX = 26.f + tw + 26.f;
        float colW = sec.w - colX - 26.f;

        // chip: "<Difficulty> Demon - GDDL Tier N"
        std::string diffName = diff > 0 ? profile::difficultyName(diff) : "Demon";
        std::string tierText = t.tier > 0 ? std::to_string(t.tier) : (t.tier < 0 ? "..." : "-");
        auto chip = makePill(fmt::format("{}{}GDDL Tier {}", diffName, kSep, tierText), false, s, th::pal().panel);
        chip->setPosition({sec.x(colX), sec.y(bodyTop + 22.f)});
        panel->addChild(chip, 3);

        // name
        auto name = lab(t.name.empty() ? fmt::format("Level {}", t.id) : t.name, true, 40.f, s, th::pal().textStrong);
        th::fitWidth(name, colW * s);
        put(panel, name, sec.x(colX), sec.y(bodyTop + 55.f));

        // description (GD level description, decoded)
        std::string desc = t.desc;
        if (desc.empty()) desc = t.haveLevel ? "No description." : (t.loading ? "Loading level info..." : "Level info is not available.");
        auto descLabel = wrappedLabel(desc, 13.f, s, colW, th::pal().textSub, 3);
        descLabel->setAnchorPoint({0.f, 1.f});
        descLabel->setPosition({sec.x(colX), sec.y(bodyTop + 84.f)});
        panel->addChild(descLabel, 3);

        // progress: bar = normal-mode best
        float pTop = bodyTop + 175.f;
        put(panel, lab(fmt::format("Your progress{}best run", kSep), false, 12.f, s, th::pal().textSub), sec.x(colX), sec.y(pTop + 7.f));
        std::string best = t.played ? fmt::format("{}%", t.normal) : "Not played yet";
        put(panel, lab(best, true, 12.f, s, th::pal().textHi), sec.x(colX + colW), sec.y(pTop + 7.f), 1.f);
        addBar(panel, sec.x(colX), sec.y(pTop + 20.f + 10.f), colW * s, 10.f * s, t.normal / 100.f);

        float sx = sec.x(colX);
        float sy = sec.y(pTop + 44.f);
        for (auto const& text : {fmt::format("Attempts: {}", t.attempts), fmt::format("Practice best: {}%", t.practice),
                                 fmt::format("Normal best: {}%", t.normal)}) {
            auto l = lab(text, false, 12.f, s, th::pal().textHint);
            put(panel, l, sx, sy);
            sx += labW(l) + 18.f * s;
        }

        // Play Level (full width, blue)
        bool loading = m_loadingID == t.id;
        auto play = th::gradientButton({(sec.w - 52.f) * s, 56.f * s}, loading ? "Loading..." : "Play Level", this,
                                       menu_selector(GoalsPage::onPlay), loading);
        addItem(sec, play, sec.w / 2.f, bodyTop + th_ + 18.f + 28.f, t.id);
    }

    // ---- current goal -------------------------------------------------------------------------
    void GoalsPage::addCurrent(float top, float h, goals::Goal const* g) {
        float s = m_s;
        auto sec = makeSec(m_scroll->m_contentLayer, m_contentH, s, top, h);
        auto panel = sec.node;

        auto yearLabel = lab(fmt::format("{} GOAL", m_today.year), true, 11.f, s, th::pal().textSub);
        put(panel, yearLabel, sec.x(24.f), sec.y(33.f));

        if (!g) {
            put(panel, lab("No goal set yet", true, 18.f, s, th::pal().textHi), sec.x(24.f), sec.y(62.f));
            put(panel, lab(daysLeftText(m_today.daysLeft), false, 13.f, s, th::pal().textSub), sec.x(sec.w - 24.f), sec.y(33.f), 1.f);
            return;
        }

        // status pill next to the label
        auto pill = makePill(g->completed ? "Achieved" : "In progress", true, s, th::pal().panel);
        pill->setPosition({sec.x(24.f) + labW(yearLabel) + 12.f * s, sec.y(33.f + 10.f)});
        panel->addChild(pill, 3);
        put(panel, lab(daysLeftText(m_today.daysLeft), false, 13.f, s, th::pal().textSub), sec.x(sec.w - 24.f), sec.y(33.f), 1.f);

        // thumbnail 192x108 (level goals) or a big "T##" badge (tier goals)
        float rowTop = 60.f;
        if (g->kind == goals::Kind::Level && g->levelID > 0) {
            auto thumb = levelThumb(g->levelID, {192.f * s, 108.f * s}, s);
            thumb->setPosition({sec.x(24.f), sec.y(rowTop + 108.f)});
            panel->addChild(thumb, 2);
        } else {
            auto badge = th::panel({192.f * s, 108.f * s}, th::pal().inset, th::pal().border);
            badge->setPosition({sec.x(24.f), sec.y(rowTop + 108.f)});
            auto text = lab(fmt::format("T{}", g->targetTier), true, 44.f, s, th::pal().textHi);
            th::fitWidth(text, 168.f * s);
            text->setPosition({96.f * s, 54.f * s});
            badge->addChild(text, 1);
            panel->addChild(badge, 2);
        }

        // title + subtitle
        float textX = 24.f + 192.f + 20.f;
        float btnW = 132.f;
        float textW = sec.w - 24.f - btnW - 20.f - textX;
        auto title = lab(goals::title(*g), true, 28.f, s, th::pal().textStrong);
        th::fitWidth(title, textW * s);
        put(panel, title, sec.x(textX), sec.y(rowTop + 44.f));
        auto subtitle = lab(goals::subtitle(*g), false, 13.f, s, th::pal().textSub);
        th::fitWidth(subtitle, textW * s);
        put(panel, subtitle, sec.x(textX), sec.y(rowTop + 76.f));

        // buttons: Play Level (level goals only) + Change goal (not once achieved)
        bool play = g->kind == goals::Kind::Level && g->levelID > 0;
        bool change = !g->completed;
        float bx = sec.w - 24.f - btnW / 2.f;
        float firstY = rowTop + (play && change ? 20.f : 54.f);
        if (play) {
            bool loading = m_loadingID == g->levelID;
            auto btn = th::gradientButton({btnW * s, 40.f * s}, loading ? "Loading..." : "Play Level", this,
                                          menu_selector(GoalsPage::onPlay), loading);
            addItem(sec, btn, bx, firstY, g->levelID);
            firstY += 48.f;
        }
        if (change) {
            auto btn = CCMenuItemSpriteExtra::create(outlineButton("Change goal", btnW, 40.f, 13.f, s), this,
                                                     menu_selector(GoalsPage::onChangeGoal));
            addItem(sec, btn, bx, firstY);
        }

        // progress: hardest tier among ALL completions vs the target tier
        float pTop = rowTop + 108.f + 16.f;
        std::string hardest = m_sum.hardestTier > 0
            ? fmt::format("Your hardest: Tier {} ({})", m_sum.hardestTier, m_sum.hardestName.empty() ? "unknown" : m_sum.hardestName)
            : std::string("Your hardest: no GDDL-rated demon yet");
        auto left = lab(hardest, false, 12.f, s, th::pal().textSub);
        th::fitWidth(left, (sec.w - 48.f - 160.f) * s);
        put(panel, left, sec.x(24.f), sec.y(pTop + 7.f));
        put(panel, lab(fmt::format("Tier {} of {}", m_sum.hardestTier, g->targetTier), false, 12.f, s, th::pal().textSub),
            sec.x(sec.w - 24.f), sec.y(pTop + 7.f), 1.f);
        float frac = g->targetTier > 0 ? static_cast<float>(m_sum.hardestTier) / static_cast<float>(g->targetTier) : 0.f;
        addBar(panel, sec.x(24.f), sec.y(pTop + 22.f + 10.f), (sec.w - 48.f) * s, 10.f * s, frac);
    }

    // ---- set goal -------------------------------------------------------------------------------
    void GoalsPage::addSetPanel(float top, float h, int year, goals::Goal const* next) {
        float s = m_s;
        auto sec = makeSec(m_scroll->m_contentLayer, m_contentH, s, top, h);
        auto panel = sec.node;
        bool levelKind = m_pickKind == goals::Kind::Level;

        put(panel, lab(fmt::format("{} your {} goal", m_editing ? "Change" : "Set", year), true, 20.f, s, th::pal().textHi),
            sec.x(24.f), sec.y(22.f + 14.f));
        put(panel, lab("Pick one", false, 12.f, s, th::pal().textHint), sec.x(sec.w - 24.f), sec.y(22.f + 14.f), 1.f);

        // two radio cards
        float cardTop = 22.f + 28.f + 16.f;
        float cardH = 172.f;
        float cardW = (sec.w - 48.f - 16.f) / 2.f;
        for (int i = 0; i < 2; i++) {
            bool isLevel = i == 0;
            bool on = isLevel == levelKind;
            float cx = 24.f + i * (cardW + 16.f);

            auto card = th::panel({cardW * s, cardH * s}, th::pal().panelInner, on ? th::accent() : th::pal().border);
            card->setPosition({sec.x(cx), sec.y(cardTop + cardH)});
            panel->addChild(card, 2);
            auto L = [&](float t) { return (cardH - t) * s; }; // card-local y from a top offset

            // radio circle (rings + dot, all opaque; no drawDot)
            auto radio = CCDrawNode::create();
            ccColor4F none = ccc4f(0.f, 0.f, 0.f, 0.f);
            CCPoint rc = {(16.f + 8.f) * s, L(16.f + 12.f)};
            radio->drawCircle(rc, 8.f * s, th::c4f(on ? th::accent() : th::pal().radioOff), 0.f, none, 24);
            radio->drawCircle(rc, 5.5f * s, th::c4f(th::pal().panelInner), 0.f, none, 24);
            if (on) radio->drawCircle(rc, 3.2f * s, th::c4f(th::accent()), 0.f, none, 20);
            card->addChild(radio, 3);

            std::string cardTitle = isLevel ? "Beat a level or harder" : fmt::format("Beat a Tier {} demon", m_pickTier);
            auto t = lab(cardTitle, true, 15.f, s, th::pal().textHi);
            th::fitWidth(t, (cardW - 16.f - 24.f - 10.f - 16.f) * s);
            put(card, t, (16.f + 24.f) * s, L(16.f + 12.f), 0.f, 3);

            // the title row is the radio button (a menu inside the card)
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize(card->getContentSize());
            card->addChild(menu, 6);
            auto hit = CCNode::create();
            hit->setContentSize({(cardW - 32.f) * s, 24.f * s});
            auto radioBtn = CCMenuItemSpriteExtra::create(hit, this, menu_selector(GoalsPage::onPickKind));
            radioBtn->setTag(i);
            radioBtn->setPosition({(16.f + (cardW - 32.f) / 2.f) * s, L(16.f + 12.f)});
            menu->addChild(radioBtn);

            auto blurb = wrappedLabel(isLevel
                ? "Choose a level. Beating it, or any demon with an equal or higher GDDL tier, completes the goal."
                : "Choose a GDDL tier. Any demon at that tier or higher completes the goal.",
                12.f, s, cardW - 32.f, th::pal().textSub, 2);
            blurb->setAnchorPoint({0.f, 1.f});
            blurb->setPosition({16.f * s, L(52.f)});
            card->addChild(blurb, 3);

            if (isLevel) {
                put(card, lab("Level", false, 11.f, s, th::pal().textHint), 16.f * s, L(100.f + 5.f), 0.f, 3);
                float fw = (cardW - 32.f) * s, fh = 40.f * s;
                auto field = CCNode::create();
                field->setContentSize({fw, fh});
                field->addChild(th::panel({fw, fh}, th::pal().track, th::pal().borderField), 0);
                bool have = m_pickLevelID > 0;
                std::string text = have
                    ? fmt::format("{} (Tier {})", m_pickLevelName.empty() ? fmt::format("Level {}", m_pickLevelID) : m_pickLevelName, m_pickLevelTier)
                    : "Search a level name or ID...";
                auto fl = lab(text, false, 13.f, s, have ? th::pal().textHi : th::pal().textHint);
                th::fitWidth(fl, fw - 24.f * s);
                put(field, fl, 12.f * s, fh / 2.f, 0.f, 1);
                auto fieldBtn = CCMenuItemSpriteExtra::create(field, this, menu_selector(GoalsPage::onSearchLevel));
                fieldBtn->setPosition({16.f * s + fw / 2.f, L(115.f + 20.f)});
                menu->addChild(fieldBtn);
            } else {
                // - [ Tier N ] +
                float fh = 40.f * s, bw = 40.f * s;
                float totalW = (cardW - 32.f) * s;
                float midW = totalW - 2.f * bw - 20.f * s;
                float cy = L(115.f + 20.f);
                for (int step = 0; step < 2; step++) {
                    auto b = CCNode::create();
                    b->setContentSize({bw, fh});
                    b->addChild(th::panel({bw, fh}, th::pal().track, th::pal().borderField), 0);
                    auto sign = lab(step == 0 ? "-" : "+", true, 18.f, s, th::pal().text);
                    sign->setPosition({bw / 2.f, fh / 2.f});
                    b->addChild(sign, 1);
                    auto btn = CCMenuItemSpriteExtra::create(b, this, menu_selector(GoalsPage::onTierStep));
                    btn->setTag(step);
                    btn->setPosition({16.f * s + (step == 0 ? bw / 2.f : totalW - bw / 2.f), cy});
                    menu->addChild(btn);
                }
                auto mid = th::panel({midW, fh}, th::pal().track, th::pal().borderField);
                mid->setPosition({16.f * s + bw + 10.f * s, cy - fh / 2.f});
                card->addChild(mid, 2);
                auto tl = lab(fmt::format("Tier {}", m_pickTier), true, 16.f, s, th::pal().textStrong);
                tl->setPosition({midW / 2.f, fh / 2.f});
                mid->addChild(tl, 1);
            }
        }

        // footer: suggestion (left), Cancel + Set (right)
        float footTop = cardTop + cardH + 16.f;
        int hardest = m_sum.hardestTier;
        std::string suggestion;
        if (hardest > 0) {
            int lo = std::min(goals::kMaxTier, hardest + 2), hi = std::min(goals::kMaxTier, hardest + 4);
            suggestion = lo == hi ? fmt::format("Suggested from your hardest (Tier {}): Tier {}", hardest, lo)
                                  : fmt::format("Suggested from your hardest (Tier {}): Tier {} to {}", hardest, lo, hi);
        } else {
            suggestion = "Beat a GDDL-rated demon to get a suggestion";
        }
        auto sug = lab(suggestion, false, 12.f, s, th::pal().textHint);
        th::fitWidth(sug, (sec.w - 48.f - 190.f - (m_editing ? 110.f : 0.f)) * s);
        put(panel, sug, sec.x(24.f), sec.y(footTop + 20.f));

        bool valid = levelKind ? (m_pickLevelID > 0 && m_pickLevelTier > 0) : true;
        float setW = 176.f;
        auto setBtn = th::gradientButton({setW * s, 40.f * s}, fmt::format("Set as {} goal", year), this,
                                         menu_selector(GoalsPage::onSetGoal), !valid);
        addItem(sec, setBtn, sec.w - 24.f - setW / 2.f, footTop + 20.f);
        if (m_editing) {
            auto cancel = CCMenuItemSpriteExtra::create(outlineButton("Cancel", 96.f, 40.f, 13.f, s), this,
                                                        menu_selector(GoalsPage::onCancelEdit));
            addItem(sec, cancel, sec.w - 24.f - setW - 12.f - 48.f, footTop + 20.f);
        }

        if (m_mode == SetMode::Next && next) {
            auto line = lab(fmt::format("Next year: {}", goals::title(*next)), false, 12.f, s, th::pal().textSub);
            th::fitWidth(line, (sec.w - 48.f) * s);
            put(panel, line, sec.x(24.f), sec.y(footTop + 40.f + 16.f));
        }
    }

    // ---- past goals ------------------------------------------------------------------------------
    void GoalsPage::addPast(float top, float h, std::vector<goals::Goal> const& past) {
        float s = m_s;
        auto sec = makeSec(m_scroll->m_contentLayer, m_contentH, s, top, h);
        auto panel = sec.node;

        put(panel, lab("Past goals", true, 20.f, s, th::pal().textHi), sec.x(24.f), sec.y(22.f + 12.f));

        if (past.empty()) {
            put(panel, lab("No past goals yet", false, 13.f, s, th::pal().textHint), sec.x(24.f), sec.y(22.f + 24.f + 12.f + 15.f));
            return;
        }

        float rowW = sec.w - 48.f;
        float y = 22.f + 24.f + 12.f;
        for (auto const& g : past) {
            auto row = th::panel({rowW * s, kPastRowH * s}, th::pal().panelInner, th::pal().borderSoft);
            row->setPosition({sec.x(24.f), sec.y(y + kPastRowH)});
            panel->addChild(row, 2);
            float cy = kPastRowH * s / 2.f;

            auto year = lab(std::to_string(g.year), true, 16.f, s, th::pal().text);
            put(row, year, 14.f * s, cy, 0.f, 3);
            float titleX = 14.f * s + labW(year) + 14.f * s;

            // right side: pill, then a detail text left of it
            auto pill = makePill(g.completed ? "Achieved" : "Not reached", g.completed, s, th::pal().panelInner);
            float pw = pill->getContentSize().width;
            pill->setPosition({rowW * s - 14.f * s - pw, cy - pill->getContentSize().height / 2.f});
            row->addChild(pill, 3);

            std::string detail;
            if (g.completed) {
                std::string done = g.completedLevelName.empty() ? levelnames::remembered(g.completedLevelID) : g.completedLevelName;
                std::string name = done.empty() ? (g.completedLevelID > 0 ? fmt::format("Level {}", g.completedLevelID) : std::string("a demon")) : done;
                detail = g.completedTier > 0 ? fmt::format("with {}{}Tier {}", name, kSep, g.completedTier) : fmt::format("with {}", name);
            } else {
                detail = g.bestTierThatYear > 0 ? fmt::format("best that year: Tier {}", g.bestTierThatYear) : std::string("best that year: none rated");
            }
            auto detailLabel = lab(detail, false, 12.f, s, th::pal().textSub);
            float rightX = rowW * s - 14.f * s - pw - 12.f * s;
            float maxDetail = std::max(10.f * s, (rightX - titleX) * 0.45f);
            th::fitWidth(detailLabel, maxDetail);
            put(row, detailLabel, rightX, cy, 1.f, 3);

            auto title = lab(goals::title(g), false, 14.f, s, th::pal().textHi);
            th::fitWidth(title, std::max(10.f * s, rightX - labW(detailLabel) - 12.f * s - titleX));
            put(row, title, titleX, cy, 0.f, 3);

            y += kPastRowH + kPastRowGap;
        }
    }

    // ---- callbacks -----------------------------------------------------------------------------------
    void GoalsPage::onChangeTarget(CCObject*) {
        WeakRef<GoalsPage> weak = this;
        LevelSearchPopup::create("Choose a target", [weak](gddl::SearchHit const& hit) {
            std::string name = hit.name.empty() ? fmt::format("Level {}", hit.id) : hit.name;
            gddl::storeTier(hit.id, hit.tier, hit.rating > 0.0 ? std::optional<double>(hit.rating) : std::nullopt);
            goals::setTarget(hit.id, name);
            if (auto self = weak.lock()) {
                self->m_targetLevel = nullptr;
                self->m_targetRequested = 0;
                self->m_targetPending = 0;
                self->rebuildLater();
            }
        })->show();
    }

    void GoalsPage::onPlay(CCObject* sender) {
        int id = static_cast<CCNode*>(sender)->getTag();
        if (id <= 0 || m_loadingID != 0) return;

        // Already downloaded: straight into the level.
        if (auto level = levels::savedWithData(id)) {
            levels::play(level);
            return;
        }

        // Otherwise let GD download it, then show the level page (same flow as the Advisor's Play Level).
        m_loadingID = id;
        m_targetPending = 0; // levels::download keeps ONE callback: this download replaces a pending info download
        this->scheduleOnce(schedule_selector(GoalsPage::onLoadTimeout), 25.f);
        this->rebuildLater();
        WeakRef<GoalsPage> weak = this;
        levels::download(id, [weak, id](GJGameLevel* level) {
            auto self = weak.lock();
            if (!self || self->m_loadingID != id) return; // page closed, or the timeout already took over
            self->m_loadingID = 0;
            self->unschedule(schedule_selector(GoalsPage::onLoadTimeout));
            if (level) levels::openInfo(level);
            else levels::openBrowserSearch(id);
            self->rebuildLater();
        });
    }

    void GoalsPage::onLoadTimeout(float) {
        int id = m_loadingID;
        if (id == 0) return;
        m_loadingID = 0;
        levels::openBrowserSearch(id); // GD never answered: fall back to the search scene
        this->rebuildLater();
    }

    void GoalsPage::onChangeGoal(CCObject*) {
        m_editing = true;
        this->rebuildLater();
    }

    void GoalsPage::onCancelEdit(CCObject*) {
        m_editing = false;
        this->rebuildLater();
    }

    void GoalsPage::onPickKind(CCObject* sender) {
        m_pickKind = static_cast<CCNode*>(sender)->getTag() == 0 ? goals::Kind::Level : goals::Kind::Tier;
        this->rebuildLater();
    }

    void GoalsPage::onTierStep(CCObject* sender) {
        int dir = static_cast<CCNode*>(sender)->getTag() == 0 ? -1 : 1;
        m_pickKind = goals::Kind::Tier;
        m_pickTierAuto = false;
        m_pickTier = std::clamp(m_pickTier + dir, 1, goals::kMaxTier);
        this->rebuildLater();
    }

    void GoalsPage::onSearchLevel(CCObject*) {
        m_pickKind = goals::Kind::Level;
        WeakRef<GoalsPage> weak = this;
        LevelSearchPopup::create("Choose a level", [weak](gddl::SearchHit const& hit) {
            auto self = weak.lock();
            if (!self) return;
            gddl::storeTier(hit.id, hit.tier, hit.rating > 0.0 ? std::optional<double>(hit.rating) : std::nullopt);
            self->m_pickKind = goals::Kind::Level;
            self->m_pickLevelID = hit.id;
            self->m_pickLevelName = hit.name.empty() ? fmt::format("Level {}", hit.id) : hit.name;
            self->m_pickLevelTier = hit.tier;
            self->rebuildLater();
        })->show();
    }

    void GoalsPage::onSetGoal(CCObject*) {
        bool level = m_pickKind == goals::Kind::Level;
        if (level && (m_pickLevelID <= 0 || m_pickLevelTier <= 0)) return;
        bool ok = goals::setGoal(m_setYear, m_pickKind, level ? m_pickLevelID : 0, level ? m_pickLevelName : std::string(),
                                 level ? m_pickLevelTier : m_pickTier);
        if (!ok) return;
        m_editing = false;
        m_fetchTried = false; // the new baseline may leave other tiers to look up
        m_pickLevelID = 0;
        m_pickLevelName.clear();
        m_pickLevelTier = 0;
        this->rebuildLater();
    }
}
