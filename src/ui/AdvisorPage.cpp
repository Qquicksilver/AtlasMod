#include "AdvisorPage.hpp"
#include "LevelOpener.hpp"
#include "SkillWeb.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "../data/Settings.hpp"
#include "../data/HardestCheck.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // ---- constants (880-wide design space, multiplied by s = pageWidth / 880) ---------
    namespace {
        constexpr float kDesignW = 880.f;
        constexpr float kPad = 32.f;
        constexpr float kContentW = kDesignW - 2.f * kPad; // 816
        constexpr float kGap = 24.f;
        constexpr float kHeaderH = 54.f;
        constexpr float kWebH = 490.f;
        constexpr float kColGap = 20.f;
        constexpr float kColH = 410.f;
        constexpr float kSkillH = 212.f;
        constexpr float kPanelPad = 18.f;
        constexpr float kCardH = 88.f;
        constexpr float kCardStride = 98.f;
        constexpr float kPlayW = 84.f;   // "Play Level" button
        constexpr float kPlayH = 26.f;
        constexpr float kPlayMargin = 8.f;
        constexpr float kCardsTop = 108.f;
        constexpr float kRadius = 170.f;

        // Design sizes are CSS-like font sizes; labelPx wants a line height, so scale them up a little.
        constexpr float kLine = 1.2f;
        // The GD fonts have no reliable middle dot, so ASCII separators are used.
        constexpr char const* kSep = " - ";

        CCLabelBMFont* lab(std::string const& t, bool bold, float px, float s, ccColor3B color) {
            return th::labelPx(t, bold ? th::fontBold() : th::fontText(), px * kLine, s, color);
        }

        float labW(CCNode* n) {
            return n->getContentSize().width * n->getScale();
        }

        // Dark box with diagonal stripes (shown behind thumbnails and while loading).
        CCNode* thumbPlaceholder(CCSize size, float s) {
            auto node = CCNode::create();
            node->setContentSize(size);
            node->setAnchorPoint({0.f, 0.f});
            node->addChild(th::rect(size, th::pal().inset), 0);

            auto draw = CCDrawNode::create();
            float w = size.width, h = size.height;
            float step = 8.f * s;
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

        // Skillset chip: primary (accent outline, bright text) or secondary (grey outline, dim text). Anchored bottom-left.
        CCNode* makeChip(std::string const& text, bool light, float s, ccColor3B cardFill) {
            auto l = lab(text, true, 9.f, s, light ? th::pal().heading : th::pal().textSub);
            float h = 18.f * s;
            float w = labW(l) + 16.f * s;
            auto node = CCNode::create();
            node->setContentSize({w, h});
            node->setAnchorPoint({0.f, 0.f});
            if (light) node->addChild(th::accentOutline({w, h}), 0);
            else node->addChild(th::panel({w, h}, cardFill, th::pal().borderHi), 0);
            l->setPosition({w / 2.f, h / 2.f});
            node->addChild(l, 1);
            return node;
        }

        // Rounded bar. The fill never gets narrower than the bar is high so the corners stay round.
        void addBar(CCNode* parent, float x, float y, float w, float h, float frac, ccColor3B fill) {
            auto track = th::panel({w, h}, th::pal().track, th::pal().border);
            track->setPosition({x, y});
            parent->addChild(track, 1);
            frac = std::clamp(frac, 0.f, 1.f);
            if (frac <= 0.f) return;
            float innerH = h - 2.f;
            float fw = std::max((w - 2.f) * frac, innerH);
            auto bar = th::rounded({fw, innerH}, fill);
            bar->setPosition({x + 1.f, y + 1.f});
            parent->addChild(bar, 2);
        }
    }

    // ---- lifecycle ----------------------------------------------------------------------
    AdvisorPage* AdvisorPage::create(CCSize size, float unit) {
        auto ret = new AdvisorPage();
        if (ret->init(size, unit)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool AdvisorPage::init(CCSize size, float unit) {
        if (!CCNode::init()) return false;
        (void)unit;
        m_size = size;
        m_s = size.width / kDesignW;
        float total = kPad + kHeaderH + kGap + kWebH + kGap + kColH + kGap + kSkillH + kPad;
        m_contentH = std::max(total * m_s, size.height); // true total, never shorter than the page
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        // Full width background, no side gaps.
        this->addChild(th::pageBackground(size), 0);

        // Scroll view + scrollbar (anchor {0,0} so the position is the bottom-left corner), mouse wheel built in.
        m_scroll = ui::makeScroll(this, size, {0.f, 0.f}, 1, 4.f);

        // Background lookups first, so the first rebuild already knows whether a scan is running (the
        // recommendation requests wait for it). Callbacks only hold a WeakRef, so a closed page is never
        // touched, and scan() never calls back synchronously.
        WeakRef<AdvisorPage> weak = this;
        skills::scan([weak] {
            if (auto self = weak.lock()) self->rebuild(false);
        });
        this->rebuild(true);
        return true;
    }

    void AdvisorPage::rebuildLater() {
        // Used from button callbacks: rebuilding removes the pressed button, so wait one frame.
        WeakRef<AdvisorPage> weak = this;
        geode::queueInMainThread([weak] {
            if (auto self = weak.lock()) self->rebuild(false);
        });
    }

    void AdvisorPage::rebuild(bool firstBuild) {
        m_web = skills::compute();
        for (int c = 0; c < 2; c++) {
            if (!m_picked[c]) m_selected[c] = skills::tabForDifficulty(m_web.hardestDifficulty);
        }

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        layer->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});

        float colW = (kContentW - kColGap) / 2.f;
        float y = kPad;
        this->addHeader();
        y += kHeaderH + kGap;
        this->addWeb(y);
        y += kWebH + kGap;
        this->addColumn(0, kPad, y, colW);
        this->addColumn(1, kPad + colW + kColGap, y, colW);
        y += kColH + kGap;
        this->addSkillsets(true, kPad, y, colW);
        this->addSkillsets(false, kPad + colW + kColGap, y, colW);

        if (firstBuild) m_scroll->scrollToTop();
        else layer->setPositionY(keepY); // keep the scroll position while data trickles in

        this->requestMissing();
    }

    void AdvisorPage::requestMissing() {
        // Recommendations wait until the background scan is idle, so the strong / weak skills are stable.
        if (!m_web.unlocked || skills::scanning()) return;
        for (int c = 0; c < 2; c++) {
            int d = m_selected[c];
            auto& state = m_tabs[c][d];
            if (state.status != 0) continue;
            state.status = 1;
            WeakRef<AdvisorPage> weak = this;
            auto kind = c == 0 ? skills::Kind::Comfort : skills::Kind::Weakness;
            skills::fetchRecommendations(kind, d, m_web, [weak, c, d](std::vector<skills::Rec> recs) {
                auto self = weak.lock();
                if (!self) return;
                self->m_tabs[c][d].status = 2;
                self->m_tabs[c][d].recs = std::move(recs);
                self->rebuild(false);
            });
        }
    }

    // ---- header ---------------------------------------------------------------------------
    void AdvisorPage::addHeader() {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;

        auto title = lab("Advisor", true, 30.f, s, th::pal().heading);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({X(kPad), Y(kPad + 15.f)});
        layer->addChild(title, 5);

        std::string sub;
        if (m_web.ratedDemons > 0) {
            sub = fmt::format("Built from your {} GDDL-rated demon{}{}your hardest: Tier {}", m_web.ratedDemons,
                              m_web.ratedDemons == 1 ? "" : "s", kSep, m_web.hardestTier);
        } else {
            sub = skills::scanning() ? "Reading your demons..."
                : m_web.readFailed ? skills::kReadFailedText : "No GDDL-rated demons yet";
        }
        auto subLabel = lab(sub, false, 13.f, s, th::pal().textMuted);
        subLabel->setAnchorPoint({0.f, 0.5f});
        subLabel->setPosition({X(kPad), Y(kPad + 43.f)});
        layer->addChild(subLabel, 5);
    }

    // ---- skill web ------------------------------------------------------------------------------
    void AdvisorPage::addWeb(float top) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float pw = kContentW * s, ph = kWebH * s;
        auto panel = th::panel({pw, ph}); // #15171B / #2A2D33
        panel->setPosition({X(kPad), Y(top + kWebH)});
        layer->addChild(panel, 3);
        auto L = [&](float topOffset) { return (kWebH - topOffset) * s; };

        auto title = lab("Skill web", true, 16.f, s, th::pal().heading);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({20.f * s, L(26.f)});
        panel->addChild(title, 4);

        CCPoint center = {pw / 2.f, L(255.f)};
        float radius = kRadius * s;
        auto web = SkillWeb::createFromWeb(m_web, radius, true, s);
        web->setPosition(center);
        panel->addChild(web, 2);

        // locked / loading state, or rated demons without any of these eight tags
        bool hasData = false;
        for (auto const& axis : m_web.axes) hasData = hasData || axis.value > 0.f;
        if (!m_web.unlocked || !hasData) {
            std::string msg = skills::scanning() ? "Reading your demons..."
                : m_web.readFailed ? skills::kReadFailedText
                : m_web.unlocked ? "No skill tags on your demons yet" : skills::kLockedText;
            auto note = lab(msg, false, 13.f, s, th::pal().text);
            th::fitWidth(note, radius * 1.5f);
            float nw = labW(note) + 24.f * s, nh = 30.f * s;
            auto back = th::rounded({nw, nh}, th::pal().panel, 235);
            back->setPosition({center.x - nw / 2.f, center.y - nh / 2.f});
            panel->addChild(back, 5);
            note->setPosition(center);
            panel->addChild(note, 6);
        }

        // legend
        auto strongL = lab("Strong skill", false, 11.f, s, th::pal().textMuted);
        auto weakL = lab("Weak skill", false, 11.f, s, th::pal().textMuted);
        auto noteL = lab("Tier = hardest demon with that skill in its top 3", false, 11.f, s, th::pal().textMuted);
        float r = 4.f * s, sp = 6.f * s, gap = 16.f * s;
        float total = (2 * r + sp + labW(strongL)) + gap + (2 * r + sp + labW(weakL)) + gap + labW(noteL);
        float x = (pw - total) / 2.f, ly = L(466.f);
        ccColor4F none = ccc4f(0.f, 0.f, 0.f, 0.f);
        auto legend = CCDrawNode::create();
        panel->addChild(legend, 3);
        auto place = [&](CCLabelBMFont* label, ccColor3B const* dot) {
            if (dot) {
                legend->drawCircle({x + r, ly}, r, th::c4f(*dot), 0.f, none, 16);
                x += 2 * r + sp;
            }
            label->setAnchorPoint({0.f, 0.5f});
            label->setPosition({x, ly});
            panel->addChild(label, 4);
            x += labW(label) + gap;
        };
        place(strongL, &th::pal().webStrong);
        place(weakL, &th::pal().webWeak);
        place(noteL, nullptr);
    }

    // ---- recommendation columns ---------------------------------------------------------------
    void AdvisorPage::addColumn(int column, float left, float top, float width) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float pw = width * s, ph = kColH * s;
        auto panel = th::panel({pw, ph});
        panel->setPosition({X(left), Y(top + kColH)});
        layer->addChild(panel, 3);
        auto L = [&](float topOffset) { return (kColH - topOffset) * s; };

        bool comfort = column == 0;
        auto title = lab(comfort ? "Comfort Levels" : "Weakness Levels", true, 16.f, s, th::pal().heading);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({kPanelPad * s, L(26.f)});
        panel->addChild(title, 4);

        std::string subText = comfort
            ? fmt::format("Top skillset is one of your strongest{}near your tier", kSep)
            : fmt::format("Top skillset is one of your weakest{}train these", kSep);
        auto sub = lab(subText, false, 11.f, s, th::pal().textMuted);
        sub->setAnchorPoint({0.f, 0.5f});
        sub->setPosition({kPanelPad * s, L(48.f)});
        th::fitWidth(sub, (width - 2.f * kPanelPad) * s);
        panel->addChild(sub, 4);

        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({pw, ph});
        panel->addChild(menu, 6);

        // ---- segmented tab bar ----
        float innerW = width - 2.f * kPanelPad;
        float barH = 32.f, segH = 24.f, inset = 4.f;
        auto track = th::panel({innerW * s, barH * s}, th::pal().track, th::pal().border);
        track->setPosition({kPanelPad * s, L(64.f + barH)});
        panel->addChild(track, 2);
        float segW = (innerW - 2.f * inset) / skills::kTabCount;
        for (int d = 0; d < skills::kTabCount; d++) {
            bool selected = d == m_selected[column];
            auto node = CCNode::create();
            node->setContentSize({segW * s, segH * s});
            if (selected) node->addChild(th::accentOutline({segW * s, segH * s}), 0);
            auto label = lab(skills::kTabNames[d], true, 10.f, s, selected ? th::pal().heading : th::pal().textDim);
            th::fitWidth(label, (segW - 6.f) * s);
            label->setPosition({segW * s / 2.f, segH * s / 2.f});
            node->addChild(label, 1);
            auto btn = CCMenuItemSpriteExtra::create(node, this, menu_selector(AdvisorPage::onTab));
            btn->setTag(column * 10 + d);
            btn->setPosition({(kPanelPad + inset + segW * (d + 0.5f)) * s, L(64.f + barH / 2.f)});
            menu->addChild(btn);
        }

        // ---- cards ----
        auto cardFill = th::pal().panelInner;
        float cardW = innerW;
        int tab = m_selected[column];
        auto const& state = m_tabs[column][tab];

        auto addMessage = [&](std::string const& text) {
            float h = kCardH * 3.f + (kCardStride - kCardH) * 2.f;
            auto box = th::panel({cardW * s, h * s}, cardFill, th::pal().border);
            box->setPosition({kPanelPad * s, L(kCardsTop + h)});
            panel->addChild(box, 2);
            auto msg = lab(text, false, 13.f, s, th::pal().textMuted);
            th::fitWidth(msg, (cardW - 20.f) * s);
            msg->setPosition({cardW * s / 2.f, h * s / 2.f});
            box->addChild(msg, 1);
        };

        auto addCard = [&](int index, skills::Rec const* rec) {
            float cy = kCardsTop + index * kCardStride;
            auto card = th::panel({cardW * s, kCardH * s}, cardFill, th::pal().border);
            card->setPosition({kPanelPad * s, L(cy + kCardH)});
            panel->addChild(card, 2);

            // 16:9 thumbnail 128x72 with the striped placeholder behind it
            float tw = 128.f * s, thh = 72.f * s;
            float tx = 8.f * s, ty = (kCardH * s - thh) / 2.f;
            auto placeholder = thumbPlaceholder({tw, thh}, s);
            placeholder->setPosition({tx, ty});
            card->addChild(placeholder, 1);

            float textX = tx + tw + 12.f * s;
            float reserved = (kPlayW + 2.f * kPlayMargin) * s; // right side: Play Level button
            float textW = cardW * s - textX - reserved;
            if (!rec) {
                auto name = lab("Loading...", true, 13.f, s, th::pal().textMuted);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({textX, kCardH * s / 2.f});
                card->addChild(name, 2);
                return;
            }

            // LazySprite loads in the background; on failure it stays empty and the stripes show.
            if (settings::thumbnails()) { // setting off: stripes only, nothing is requested
                auto thumb = LazySprite::create({tw, thh}, false);
                thumb->setAutoResize(true);
                thumb->setPosition({tx + tw / 2.f, ty + thh / 2.f});
                thumb->loadFromUrl(fmt::format("https://levelthumbs.prevter.me/thumbnail/{}/small", rec->levelID));
                card->addChild(thumb, 2);
            }

            auto name = lab(rec->name, true, 13.f, s, th::pal().heading);
            name->setAnchorPoint({0.f, 0.5f});
            name->setPosition({textX, (kCardH - 20.f) * s});
            th::fitWidth(name, textW);
            card->addChild(name, 2);

            // "POSSIBLE HARDEST" tag (cached data only): top-right corner, above the Play button, right of the name column.
            static constexpr int kTabDifficulty[] = {7, 8, 6, 9, 10}; // tab index -> GJDifficulty (inverse of tabForDifficulty)
            if (hardest::check(rec->levelID, kTabDifficulty[std::clamp(tab, 0, 4)]) == hardest::Verdict::PossibleHardest) {
                th::cornerTag(card, {cardW * s, kCardH * s}, 5.f * s, 0.75f * s, reserved - 6.f * s);
            }

            std::string tier = rec->tier > 0 ? std::to_string(rec->tier) : "-";
            auto meta = lab(fmt::format("{} Demon{}GDDL Tier {}", skills::kTabNames[tab], kSep, tier), false, 11.f, s, th::pal().textMuted);
            meta->setAnchorPoint({0.f, 0.5f});
            meta->setPosition({textX, (kCardH - 40.f) * s});
            th::fitWidth(meta, textW);
            card->addChild(meta, 2);

            // top skillset (light chip) and second skillset (outlined chip)
            int first = rec->tag1 > 0 ? rec->tag1 : rec->searchTag;
            float chipY = (kCardH - 66.f) * s - 9.f * s;
            float chipX = textX;
            if (first > 0) {
                auto chip = makeChip(skills::tagName(first), true, s, cardFill);
                chip->setPosition({chipX, chipY});
                card->addChild(chip, 2);
                chipX += chip->getContentSize().width + 6.f * s;
            }
            if (rec->tag2 > 0 && rec->tag2 != first) {
                auto chip = makeChip(skills::tagName(rec->tag2), false, s, cardFill);
                chip->setPosition({chipX, chipY});
                if (chipX + chip->getContentSize().width <= cardW * s - reserved) card->addChild(chip, 2);
            }

            // Tap the card (everything left of the Play button) to open the level page. The hit area stops
            // before the Play button so the two never overlap (CCMenu picks the first item that is hit).
            float hitW = cardW * s - reserved;
            auto hit = CCNode::create();
            hit->setContentSize({hitW, kCardH * s});
            auto btn = CCMenuItemSpriteExtra::create(hit, this, menu_selector(AdvisorPage::onLevel));
            btn->setTag(rec->levelID);
            btn->setPosition({kPanelPad * s + hitW / 2.f, L(cy + kCardH / 2.f)});
            menu->addChild(btn);

            // "Play Level": blue gradient pill on the right side of the card.
            bool loading = m_loadingID == rec->levelID;
            auto play = th::gradientButton({kPlayW * s, kPlayH * s}, loading ? "Loading..." : "Play Level", this,
                                           menu_selector(AdvisorPage::onPlay), loading);
            play->setTag(rec->levelID);
            play->setPosition({(kPanelPad + cardW - kPlayMargin - kPlayW / 2.f) * s, L(cy + kCardH / 2.f)});
            menu->addChild(play);
        };

        if (!m_web.unlocked) {
            addMessage(skills::scanning() ? std::string("Loading...")
                : m_web.readFailed ? std::string(skills::kReadFailedText) : std::string(skills::kLockedText));
        } else if (state.status != 2) {
            for (int i = 0; i < 3; i++) addCard(i, nullptr);
        } else if (state.recs.empty()) {
            addMessage("No matching levels found");
        } else {
            for (size_t i = 0; i < state.recs.size() && i < 3; i++) addCard(static_cast<int>(i), &state.recs[i]);
        }
    }

    // ---- best / weak skillsets --------------------------------------------------------------------
    void AdvisorPage::addSkillsets(bool best, float left, float top, float width) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float pw = width * s, ph = kSkillH * s;
        auto panel = th::panel({pw, ph});
        panel->setPosition({X(left), Y(top + kSkillH)});
        layer->addChild(panel, 3);
        auto L = [&](float topOffset) { return (kSkillH - topOffset) * s; };

        auto title = lab(best ? "Best Skillsets" : "Weak Skillsets", true, 16.f, s, th::pal().heading);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({kPanelPad * s, L(26.f)});
        panel->addChild(title, 4);

        float innerW = width - 2.f * kPanelPad;
        int topTier = 0; // the bars are relative to the player's strongest skill
        for (auto const& a : m_web.axes) topTier = std::max(topTier, a.hardest);
        for (int i = 0; i < 3; i++) {
            float rowTop = 56.f + i * 52.f;
            bool have = m_web.unlocked;
            auto const* axis = have ? &m_web.axes[best ? m_web.best[i] : m_web.weak[i]] : nullptr;
            std::string name = have ? skills::kAxes[best ? m_web.best[i] : m_web.weak[i]].name : "-";
            auto nameLabel = lab(name, true, 13.f, s, have ? th::pal().heading : th::pal().textMuted);
            nameLabel->setAnchorPoint({0.f, 0.5f});
            nameLabel->setPosition({kPanelPad * s, L(rowTop + 8.f)});
            panel->addChild(nameLabel, 4);

            std::string right = "Locked";
            if (have) {
                right = axis->levels > 0
                    ? fmt::format("Hardest Tier {}{}{} {}", axis->hardest, kSep, axis->levels, axis->levels == 1 ? "level" : "levels")
                    : "No levels yet";
            }
            auto rightLabel = lab(right, false, 11.f, s, th::pal().textMuted);
            rightLabel->setAnchorPoint({1.f, 0.5f});
            rightLabel->setPosition({(kPanelPad + innerW) * s, L(rowTop + 8.f)});
            th::fitWidth(rightLabel, innerW * s - labW(nameLabel) - 8.f * s);
            panel->addChild(rightLabel, 4);

            float frac = have && topTier > 0 ? static_cast<float>(axis->hardest) / static_cast<float>(topTier) : 0.f;
            addBar(panel, kPanelPad * s, L(rowTop + 24.f + 10.f), innerW * s, 10.f * s, frac,
                   best ? th::pal().webLine : th::pal().webWeak);
        }
    }

    // ---- callbacks ----------------------------------------------------------------------------------
    void AdvisorPage::onTab(CCObject* sender) {
        int tag = static_cast<CCNode*>(sender)->getTag();
        int column = tag / 10, tab = tag % 10;
        if (column < 0 || column > 1 || tab < 0 || tab >= skills::kTabCount) return;
        m_selected[column] = tab;
        m_picked[column] = true;
        this->rebuildLater();
    }

    void AdvisorPage::onLevel(CCObject* sender) {
        int id = static_cast<CCNode*>(sender)->getTag();
        if (id <= 0) return;
        // Same thing as typing the level ID into GD's search box: the browser shows that level.
        levels::openBrowserSearch(id);
    }

    void AdvisorPage::onPlay(CCObject* sender) {
        int id = static_cast<CCNode*>(sender)->getTag();
        if (id <= 0 || m_loadingID != 0) return;

        // Already downloaded: straight into the level.
        if (auto level = levels::savedWithData(id)) {
            levels::play(level);
            return;
        }

        // Not downloaded: let GD download it (GameLevelManager::downloadLevel), then show the level page.
        m_loadingID = id;
        this->scheduleOnce(schedule_selector(AdvisorPage::onLoadTimeout), 25.f);
        this->rebuildLater();
        WeakRef<AdvisorPage> weak = this;
        levels::download(id, [weak, id](GJGameLevel* level) {
            auto self = weak.lock();
            if (!self || self->m_loadingID != id) return; // page closed, or the timeout already took over
            self->m_loadingID = 0;
            self->unschedule(schedule_selector(AdvisorPage::onLoadTimeout));
            if (level) levels::openInfo(level);
            else levels::openBrowserSearch(id);
            self->rebuildLater();
        });
    }

    void AdvisorPage::onLoadTimeout(float) {
        int id = m_loadingID;
        if (id == 0) return;
        m_loadingID = 0;
        levels::openBrowserSearch(id); // GD never answered: fall back to the search scene
        this->rebuildLater();
    }
}
