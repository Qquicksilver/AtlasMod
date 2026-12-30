#include "ListPage.hpp"
#include "AtlasLayer.hpp"
#include "LevelOpener.hpp"
#include "PlayerRow.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "../data/Settings.hpp"
#include "../data/AtlasServer.hpp"
#include "../data/HardestCheck.hpp"
#include "../data/KnownAccounts.hpp"
#include "../data/ProfileService.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // ---- constants (1080-wide design space, multiplied by s = pageWidth / 1080) ---------
    namespace {
        constexpr float kDesignW = 1080.f;
        constexpr float kPad = 32.f;
        constexpr float kContentW = kDesignW - 2.f * kPad; // 1016
        constexpr float kHeaderH = 54.f;
        constexpr float kTabsGap = 16.f;
        constexpr float kTabsW = 600.f; // 4 segments of 148
        constexpr float kTabsH = 36.f;
        constexpr float kTabsInset = 4.f;
        constexpr float kRowsGap = 16.f;
        constexpr float kRowH = 100.f;
        constexpr float kRowStride = 110.f;
        constexpr float kThumbW = 135.f; // 16:9 at 76 high
        constexpr float kThumbH = 76.f;
        constexpr float kPlayW = 112.f;
        constexpr float kPlayH = 34.f;
        constexpr float kRowPad = 20.f;
        constexpr float kPagerGap = 16.f;
        constexpr float kPagerH = 40.f;
        constexpr float kMessageH = 170.f;
        constexpr int kPageSize = 50; // Legacy rows per page

        // Player List rows
        constexpr float kPRowH = 76.f;
        constexpr float kPRowStride = 86.f;
        constexpr int kPlayersShown = 100;

        constexpr float kLine = 1.2f; // design sizes are CSS-like font sizes; labelPx wants a line height
        constexpr char const* kSep = " - "; // ASCII separator (the GD fonts have no reliable middle dot)

        constexpr char const* kTabNames[ListPage::TabCount] = {"Main (1-75)", "Extended (76-150)", "Legacy (151+)",
                                                                        "Player List"};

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
            float step = 10.f * s;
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

        // Placeholder + LazySprite in a node of exactly `size`. Failure leaves the stripes.
        CCNode* urlThumb(std::string const& url, CCSize size, float s) {
            auto node = CCNode::create();
            node->setContentSize(size);
            node->setAnchorPoint({0.f, 0.f});
            node->addChild(thumbPlaceholder(size, s), 0);
            if (!url.empty() && settings::thumbnails()) { // setting off: stripes only, nothing is requested
                auto thumb = LazySprite::create(size, false);
                thumb->setAutoResize(true);
                thumb->setPosition({size.width / 2.f, size.height / 2.f});
                thumb->loadFromUrl(url);
                node->addChild(thumb, 1);
            }
            return node;
        }

        // Highlighted (outlined) pill. Anchored bottom-left.
        CCNode* makePill(std::string const& text, float s) {
            auto l = lab(text, true, 10.f, s, th::pal().heading);
            float h = 22.f * s;
            float w = labW(l) + 22.f * s;
            auto node = CCNode::create();
            node->setContentSize({w, h});
            node->setAnchorPoint({0.f, 0.f});
            node->addChild(th::accentOutline({w, h}), 0);
            l->setPosition({w / 2.f, h / 2.f});
            node->addChild(l, 1);
            return node;
        }

        // Outlined button sprite (panel fill, accent border); `dim` = unavailable look.
        CCNode* outlineButton(std::string const& text, float w, float h, float px, float s, bool dim = false) {
            auto node = CCNode::create();
            node->setContentSize({w * s, h * s});
            node->addChild(th::panel({w * s, h * s}, th::pal().panel, dim ? th::pal().borderSoft : th::accent()), 0);
            auto l = lab(text, true, px, s, dim ? th::pal().textFaint : th::pal().text);
            th::fitWidth(l, (w - 12.f) * s);
            l->setPosition({w * s / 2.f, h * s / 2.f});
            node->addChild(l, 1);
            return node;
        }

        std::string ageText(int64_t age) {
            if (age == std::numeric_limits<int64_t>::max()) return "";
            if (age < 0) age = 0;
            int64_t minutes = age / 60;
            if (minutes < 1) return "just now";
            if (minutes < 120) return fmt::format("{} min ago", minutes);
            int64_t hours = minutes / 60;
            if (hours < 48) return fmt::format("{} h ago", hours);
            return fmt::format("{} d ago", hours / 24);
        }
    }

    // ---- lifecycle ----------------------------------------------------------------------
    ListPage* ListPage::create(CCSize size, float unit) {
        auto ret = new ListPage();
        if (ret->init(size, unit)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool ListPage::init(CCSize size, float unit) {
        if (!CCNode::init()) return false;
        (void)unit;
        m_size = size;
        m_s = size.width / kDesignW;
        m_contentH = size.height;
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        // Full width background, no side gaps.
        this->addChild(th::pageBackground(size), 0);

        // Scroll view + scrollbar (anchor {0,0} so the position is the bottom-left corner), mouse wheel built in.
        m_scroll = ui::makeScroll(this, size, {0.f, 0.f}, 1, 4.f);

        this->rebuild(true);
        return true;
    }

    void ListPage::rebuildLater(bool toTop) {
        // Used from button callbacks: rebuilding removes the pressed button, so wait one frame.
        WeakRef<ListPage> weak = this;
        geode::queueInMainThread([weak, toTop] {
            if (auto self = weak.lock()) self->rebuild(toTop);
        });
    }

    // Starts (or joins) the refresh of one part. The callback only holds a WeakRef.
    void ListPage::fetch(bool legacy) {
        int part = legacy ? 1 : 0;
        if (m_waiting[part]) return;
        m_waiting[part] = true;
        WeakRef<ListPage> weak = this;
        auto cb = [weak, part](bool) {
            auto self = weak.lock();
            if (!self) return;
            self->m_waiting[part] = false;
            self->rebuild(false);
        };
        if (legacy) pointercrate::fetchLegacy(std::move(cb));
        else pointercrate::fetchList(std::move(cb));
    }

    // Refresh when due (at most once per hour, see Pointercrate.cpp). Legacy only when its tab is shown.
    void ListPage::requestData() {
        if (m_tab == TabLegacy) {
            if (pointercrate::legacyNeedsRefresh() || pointercrate::legacyFetching()) this->fetch(true);
        } else {
            if (pointercrate::listNeedsRefresh() || pointercrate::listFetching()) this->fetch(false);
        }
    }

    void ListPage::rebuild(bool toTop) {
        namespace pc = pointercrate;
        if (m_tab == TabPlayers) {
            this->rebuildPlayers(toTop);
            return;
        }
        m_progress = nullptr;
        this->stopResolving(); // the GD lookups only run while the Player List tab is shown
        m_prows.clear();
        float s = m_s;
        bool legacyTab = m_tab == TabLegacy;

        // ---- data of this build ----
        m_beaten.clear();
        for (auto const& d : profile::countedDemons()) m_beaten.insert(d.levelID);

        auto const& all = pc::demons();
        int beatenMain = 0;
        std::vector<pc::ListedDemon const*> rows;
        for (auto const& d : all) {
            if (d.position <= pc::kMainEnd && d.levelID > 0 && m_beaten.contains(d.levelID)) beatenMain++;
            bool inTab = false;
            switch (m_tab) {
                case TabMain: inTab = d.position <= pc::kMainEnd; break;
                case TabExtended: inTab = d.position > pc::kMainEnd && d.position <= pc::kExtendedEnd; break;
                default: inTab = d.position > pc::kExtendedEnd; break;
            }
            if (inTab) rows.push_back(&d);
        }
        // Legacy rows only count once the Legacy part itself was fetched (part 1 holds a few extra positions).
        bool loadedPart = legacyTab ? pc::legacyLoaded() : !all.empty();
        if (legacyTab && !loadedPart) rows.clear();
        bool haveData = loadedPart;

        bool fetching = legacyTab ? pc::legacyFetching() : pc::listFetching();
        bool failed = legacyTab ? pc::legacyFailed() : pc::listFailed();
        int64_t age = legacyTab ? pc::legacyAge() : pc::listAge();

        std::string subtitle = "Pointercrate demon list";
        if (haveData) {
            if (failed) subtitle += std::string(kSep) + "Offline - showing saved list";
            else if (auto t = ageText(age); !t.empty()) subtitle += fmt::format("{}updated {}", kSep, t);
        } else if (fetching) {
            subtitle += std::string(kSep) + "Loading...";
        } else {
            subtitle += std::string(kSep) + "Offline";
        }

        // ---- paging (Legacy only) ----
        int pages = 1;
        size_t first = 0, last = rows.size();
        if (legacyTab && rows.size() > static_cast<size_t>(kPageSize)) {
            pages = static_cast<int>((rows.size() + kPageSize - 1) / kPageSize);
            m_legacyPage = std::clamp(m_legacyPage, 0, pages - 1);
            first = static_cast<size_t>(m_legacyPage) * kPageSize;
            last = std::min(rows.size(), first + kPageSize);
        } else {
            m_legacyPage = 0;
        }

        // ---- layout ----
        float rowsTop = kPad + kHeaderH + kTabsGap + kTabsH + kRowsGap;
        float total = rowsTop;
        bool showMessage = !haveData || rows.empty();
        if (showMessage) total += kMessageH;
        else total += (last - first) * kRowStride - (kRowStride - kRowH);
        if (!showMessage && pages > 1) total += kPagerGap + kPagerH;
        total += kPad;
        m_contentH = std::max(total * s, m_size.height); // true total, never shorter than the page

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        m_playButtons.clear();
        layer->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});

        this->addHeader(subtitle, fmt::format("You've beaten {} of {} main list demons", beatenMain, pointercrate::kMainEnd));
        this->addTabs(kPad + kHeaderH + kTabsGap);

        float y = rowsTop;
        if (showMessage) {
            if (!haveData) {
                this->addMessage(y, fetching ? "Loading the list..." : "Couldn't reach Pointercrate", !fetching);
            } else {
                this->addMessage(y, "No demons here", false);
            }
        } else {
            // Only the rows of this tab / page get a LazySprite.
            for (size_t i = first; i < last; i++) {
                this->addRow(*rows[i], y);
                y += kRowStride;
            }
            if (pages > 1) this->addPager(y - (kRowStride - kRowH) + kPagerGap, m_legacyPage, pages);
        }

        if (toTop) {
            m_scroll->scrollToTop();
        } else {
            // keep the scroll position while data trickles in (clamped: the content height may have changed)
            float minY = std::min(0.f, m_size.height - m_contentH);
            layer->setPositionY(std::clamp(keepY, minY, 0.f));
        }

        this->requestData();
    }

    // ---- header -----------------------------------------------------------------------------
    CCLabelBMFont* ListPage::addHeader(std::string const& subtitle, std::string const& rightText) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;

        put(layer, lab("List", true, 30.f, s, th::pal().textStrong), X(kPad), Y(kPad + 15.f), 0.f, 5);

        auto sub = put(layer, lab(subtitle, false, 13.f, s, th::pal().textSub), X(kPad), Y(kPad + 43.f), 0.f, 5);
        th::fitWidth(sub, 560.f * s);

        auto right = put(layer, lab(rightText.empty() ? " " : rightText, false, 13.f, s, th::pal().text),
                         X(kDesignW - kPad), Y(kPad + 43.f), 1.f, 5);
        th::fitWidth(right, 420.f * s);
        return right;
    }

    // ---- segmented tabs ---------------------------------------------------------------------
    void ListPage::addTabs(float top) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float segH = kTabsH - 2.f * kTabsInset;

        auto track = th::panel({kTabsW * s, kTabsH * s}, th::pal().track, th::pal().border);
        track->setPosition({X(kPad), Y(top + kTabsH)});
        layer->addChild(track, 3);

        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize(track->getContentSize());
        track->addChild(menu, 2);

        float segW = (kTabsW - 2.f * kTabsInset) / static_cast<float>(TabCount);
        for (int t = 0; t < TabCount; t++) {
            bool selected = t == m_tab;
            auto node = CCNode::create();
            node->setContentSize({segW * s, segH * s});
            if (selected) node->addChild(th::accentOutline({segW * s, segH * s}), 0);
            auto label = lab(kTabNames[t], true, 10.f, s, selected ? th::pal().heading : th::pal().textDim);
            th::fitWidth(label, (segW - 8.f) * s);
            label->setPosition({segW * s / 2.f, segH * s / 2.f});
            node->addChild(label, 1);
            auto btn = CCMenuItemSpriteExtra::create(node, this, menu_selector(ListPage::onTab));
            btn->setTag(t);
            btn->setPosition({(kTabsInset + segW * (t + 0.5f)) * s, kTabsH * s / 2.f});
            menu->addChild(btn);
        }
    }

    // ---- one demon row ----------------------------------------------------------------------
    void ListPage::addRow(pointercrate::ListedDemon const& d, float top) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float rowW = kContentW * s, rowH = kRowH * s;
        auto Ly = [&](float fromTop) { return (kRowH - fromTop) * s; };

        bool beaten = d.levelID > 0 && m_beaten.contains(d.levelID);
        bool topThree = d.position >= 1 && d.position <= 3;

        auto row = th::panel({rowW, rowH}, th::pal().panel, topThree ? th::pal().borderHi : th::pal().border);
        row->setPosition({X(kPad), Y(top + kRowH)});
        layer->addChild(row, 3);

        if (topThree) {
            auto accent = th::rounded({4.f * s, (kRowH - 24.f) * s}, th::pal().pillHi);
            accent->setPosition({6.f * s, 12.f * s});
            row->addChild(accent, 2);
        }

        // big position
        auto pos = lab(fmt::format("#{}", d.position), true, topThree ? 34.f : 26.f, s,
                       topThree ? th::pal().textStrong : th::pal().textDim);
        th::fitWidth(pos, 82.f * s);
        put(row, pos, 58.f * s, rowH / 2.f, 0.5f, 3);

        // 16:9 thumbnail 135x76 (pointercrate's thumbnail, level thumbnail service as fallback)
        float tx = 104.f;
        std::string url = d.thumbnail;
        if (url.empty() && d.levelID > 0) url = fmt::format("https://levelthumbs.prevter.me/thumbnail/{}/small", d.levelID);
        auto thumb = urlThumb(url, {kThumbW * s, kThumbH * s}, s);
        thumb->setPosition({tx * s, (kRowH - kThumbH) / 2.f * s});
        row->addChild(thumb, 2);

        float textX = tx + kThumbW + 16.f;
        float rightReserved = kRowPad + kPlayW + 14.f + 80.f; // Play button + Beaten pill
        float textW = kContentW - textX - rightReserved;

        auto name = lab(d.name.empty() ? "Unknown" : d.name, true, 20.f, s, th::pal().textStrong);
        th::fitWidth(put(row, name, textX * s, Ly(30.f), 0.f, 3), textW * s);
        // "POSSIBLE HARDEST" tag in the row's top-right corner (never on beaten rows: they are Verdict::Beaten). Every
        // listed demon has a Pointercrate position, so the difficulty argument (10) only says "is a demon".
        if (!beaten && hardest::check(d.levelID, 10) == hardest::Verdict::PossibleHardest) {
            th::cornerTag(row, {rowW, rowH}, 6.f * s, 0.85f * s, 200.f * s);
        }

        std::string by;
        if (!d.publisher.empty()) by = "by " + d.publisher;
        if (!d.verifier.empty()) by += (by.empty() ? "" : kSep) + std::string("verified by ") + d.verifier;
        if (!by.empty()) {
            auto byLabel = lab(by, false, 13.f, s, th::pal().textSub);
            th::fitWidth(put(row, byLabel, textX * s, Ly(56.f), 0.f, 3), textW * s);
        }

        auto req = put(row, lab(fmt::format("List% {}%", d.requirement), false, 11.f, s, th::pal().textMuted), textX * s, Ly(78.f), 0.f, 3);
        if (pointercrate::isFormerNumberOne(d.levelID)) {
            auto note = lab(std::string(kSep) + "Initially placed at #1", false, 11.f, s, th::pal().textDim);
            put(row, note, textX * s + labW(req) + 2.f * s, Ly(78.f), 0.f, 3);
        }

        // "Beaten" pill, left of the Play button
        float playX = kContentW - kRowPad - kPlayW / 2.f;
        if (beaten) {
            auto pill = makePill("Beaten", s);
            auto size = pill->getContentSize();
            pill->setPosition({(playX - kPlayW / 2.f - 14.f) * s - size.width, (rowH - size.height) / 2.f});
            row->addChild(pill, 3);
        }

        // Tap the row (everything left of the Play button) = level page; Play Level = play. Neither overlaps the other
        // (CCMenu picks the first item that is hit). Demons without a GD level id have neither.
        if (d.levelID > 0) {
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({rowW, rowH});
            row->addChild(menu, 6);

            float hitW = (playX - kPlayW / 2.f - 8.f) * s;
            auto hit = CCNode::create();
            hit->setContentSize({hitW, rowH});
            auto hitBtn = CCMenuItemSpriteExtra::create(hit, this, menu_selector(ListPage::onLevel));
            hitBtn->setTag(d.levelID);
            hitBtn->setPosition({hitW / 2.f, rowH / 2.f});
            menu->addChild(hitBtn);

            bool loading = m_loadingID == d.levelID;
            auto play = th::gradientButton({kPlayW * s, kPlayH * s}, loading ? "Loading..." : "Play Level", this,
                                           menu_selector(ListPage::onPlay), loading);
            play->setTag(d.levelID);
            play->setPosition({playX * s, rowH / 2.f});
            menu->addChild(play);
            m_playButtons[d.levelID] = play;
        }
    }

    // ---- loading / empty / error panel ----------------------------------------------------------
    void ListPage::addMessage(float top, std::string const& text, bool retry) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float w = kContentW * s, h = kMessageH * s;
        auto box = th::panel({w, h});
        box->setPosition({X(kPad), Y(top + kMessageH)});
        layer->addChild(box, 3);

        auto msg = lab(text, true, 16.f, s, th::pal().textMuted);
        th::fitWidth(msg, w - 40.f * s);
        put(box, msg, w / 2.f, retry ? h - 58.f * s : h / 2.f, 0.5f, 2);

        if (retry) {
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({w, h});
            box->addChild(menu, 3);
            auto btn = CCMenuItemSpriteExtra::create(outlineButton("Retry", 120.f, 40.f, 13.f, s), this,
                                                     menu_selector(ListPage::onRetry));
            btn->setPosition({w / 2.f, 52.f * s});
            menu->addChild(btn);
        }
    }

    // ---- Legacy pager ------------------------------------------------------------------------------
    void ListPage::addPager(float top, int page, int pages) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        float w = kContentW * s, h = kPagerH * s;
        auto bar = CCNode::create(); // real content size, as every direct child of the content layer needs
        bar->setContentSize({w, h});
        bar->setAnchorPoint({0.f, 0.f});
        bar->setPosition({X(kPad), Y(top + kPagerH)});
        layer->addChild(bar, 3);

        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({w, h});
        bar->addChild(menu, 2);

        float btnW = 120.f;
        float cx = w / 2.f;
        float gap = 150.f * s; // distance from the centre to each button's centre
        bool hasPrev = page > 0, hasNext = page < pages - 1;

        auto prev = CCMenuItemSpriteExtra::create(outlineButton("Previous", btnW, kPagerH, 13.f, s, !hasPrev), this,
                                                  menu_selector(ListPage::onPrev));
        prev->setPosition({cx - gap, h / 2.f});
        prev->setEnabled(hasPrev);
        menu->addChild(prev);

        auto next = CCMenuItemSpriteExtra::create(outlineButton("Next", btnW, kPagerH, 13.f, s, !hasNext), this,
                                                  menu_selector(ListPage::onNext));
        next->setPosition({cx + gap, h / 2.f});
        next->setEnabled(hasNext);
        menu->addChild(next);

        put(bar, lab(fmt::format("Page {} of {}", page + 1, pages), false, 13.f, s, th::pal().text), cx, h / 2.f, 0.5f, 3);
    }

    // ---- callbacks ----------------------------------------------------------------------------------
    void ListPage::onTab(CCObject* sender) {
        int tab = static_cast<CCNode*>(sender)->getTag();
        if (tab < 0 || tab >= TabCount || tab == m_tab) return;
        m_tab = tab;
        m_legacyPage = 0;
        this->rebuildLater(true);
    }

    void ListPage::onPrev(CCObject*) {
        if (m_legacyPage <= 0) return;
        m_legacyPage--;
        this->rebuildLater(true);
    }

    void ListPage::onNext(CCObject*) {
        m_legacyPage++; // clamped by rebuild()
        this->rebuildLater(true);
    }

    void ListPage::onRetry(CCObject*) {
        // Direct fetch (ignores the once-per-hour throttle), then show the loading state next frame.
        if (m_tab == TabPlayers) this->fetchTop();
        else this->fetch(m_tab == TabLegacy);
        this->rebuildLater(false);
    }

    void ListPage::onLevel(CCObject* sender) {
        int id = static_cast<CCNode*>(sender)->getTag();
        if (id <= 0) return;
        // Same as the Advisor cards: GD's browser shows the level (its info page is one tap away).
        levels::openBrowserSearch(id);
    }

    // Swaps one row's Play button between "Play Level" and the dimmed "Loading..." look without rebuilding the page
    // (a rebuild would restart every thumbnail). Runs one frame after the press: the old button is the one calling us.
    void ListPage::setPlayLoading(int levelID, bool loading) {
        WeakRef<ListPage> weak = this;
        geode::queueInMainThread([weak, levelID, loading] {
            auto self = weak.lock();
            if (!self) return;
            auto it = self->m_playButtons.find(levelID);
            if (it == self->m_playButtons.end()) return; // the page was rebuilt meanwhile; the new build reads m_loadingID
            auto old = it->second;
            auto menu = old->getParent();
            if (!menu) return;
            float s = self->m_s;
            auto fresh = th::gradientButton({kPlayW * s, kPlayH * s}, loading ? "Loading..." : "Play Level", self,
                                            menu_selector(ListPage::onPlay), loading);
            fresh->setTag(levelID);
            fresh->setPosition(old->getPosition());
            old->removeFromParentAndCleanup(true);
            menu->addChild(fresh);
            it->second = fresh;
        });
    }

    void ListPage::onPlay(CCObject* sender) {
        int id = static_cast<CCNode*>(sender)->getTag();
        if (id <= 0 || m_loadingID != 0) return;

        // Already downloaded: straight into the level.
        if (auto level = levels::savedWithData(id)) {
            levels::play(level);
            return;
        }

        // Not downloaded: let GD download it, then show the level page (same flow as the Advisor).
        m_loadingID = id;
        this->scheduleOnce(schedule_selector(ListPage::onLoadTimeout), 25.f);
        this->setPlayLoading(id, true);
        WeakRef<ListPage> weak = this;
        levels::download(id, [weak, id](GJGameLevel* level) {
            auto self = weak.lock();
            if (!self || self->m_loadingID != id) return; // page closed, or the timeout already took over
            self->m_loadingID = 0;
            self->unschedule(schedule_selector(ListPage::onLoadTimeout));
            if (level) levels::openInfo(level);
            else levels::openBrowserSearch(id);
            self->setPlayLoading(id, false);
        });
    }

    void ListPage::onLoadTimeout(float) {
        int id = m_loadingID;
        if (id == 0) return;
        m_loadingID = 0;
        levels::openBrowserSearch(id); // GD never answered: fall back to the search scene
        this->setPlayLoading(id, false);
    }

    // ======================================================================================================
    // Player List tab (Pointercrate top 100 -> GD accounts)
    // ======================================================================================================

    // Starts (or joins) the top-100 refresh. The callback only holds a WeakRef.
    void ListPage::fetchTop() {
        if (m_topWaiting) return;
        m_topWaiting = true;
        m_topFailed = false;
        WeakRef<ListPage> weak = this;
        pointercrate::fetchTop100([weak](bool ok) {
            auto self = weak.lock();
            if (!self) return;
            self->m_topWaiting = false;
            self->m_topFailed = !ok;
            if (self->m_tab == TabPlayers) self->rebuild(false); // not rebuilt when another tab is open (it reads the cache)
        });
    }

    void ListPage::updateProgress() {
        if (!m_progress) return;
        int found = 0, done = 0;
        for (auto const& r : m_prows) {
            if (r.state == PlayerRow::Found) found++;
            if (r.state != PlayerRow::Pending) done++;
        }
        std::string text = m_prows.empty() ? "" : fmt::format("GD accounts found: {} of {}", found, m_prows.size());
        if (done < static_cast<int>(m_prows.size()) && m_resolving) text += " (searching...)";
        m_progress->setString(text.empty() ? " " : text.c_str());
        m_progress->setScale(m_progressScale);
        th::fitWidth(m_progress, 420.f * m_s);
    }

    void ListPage::rebuildPlayers(bool toTop) {
        namespace pc = pointercrate;
        float s = m_s;

        // ---- data: the cached top 100, in rank order ----
        std::vector<pc::RankedPlayer> list;
        for (auto const& p : pc::top100()) {
            if (p.rank >= 1 && p.rank <= kPlayersShown) list.push_back(p);
        }
        std::sort(list.begin(), list.end(), [](auto const& a, auto const& b) { return a.rank < b.rank; });
        bool haveData = !list.empty();
        bool fetching = m_topWaiting || pc::top100Fetching();

        m_prows.clear();
        m_progress = nullptr;
        m_playButtons.clear();
        for (auto const& p : list) {
            PlayerRow r;
            r.pc = p;
            // A player in the known-accounts table is looked up by account id ("#<id>", see GDUsers), not by name.
            int known = accounts::accountFor(accounts::kKnownAccounts, p.id);
            r.gdName = known > 0 ? fmt::format("#{}", known) : pc::stripClanTag(p.name);
            m_prows.push_back(std::move(r));
        }

        std::string subtitle = "Pointercrate top 100 players";
        if (haveData) {
            if (m_topFailed) subtitle += std::string(kSep) + "Offline - showing saved ranking";
            else if (auto t = ageText(pc::top100Age()); !t.empty()) subtitle += fmt::format("{}updated {}", kSep, t);
        } else if (fetching) {
            subtitle += std::string(kSep) + "Loading...";
        } else {
            subtitle += std::string(kSep) + "Offline";
        }

        // ---- layout ----
        float rowsTop = kPad + kHeaderH + kTabsGap + kTabsH + kRowsGap;
        float total = rowsTop;
        if (!haveData) total += kMessageH;
        else total += m_prows.size() * kPRowStride - (kPRowStride - kPRowH);
        total += kPad;
        m_contentH = std::max(total * s, m_size.height);

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        layer->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});

        m_progress = this->addHeader(subtitle, "");
        m_progressScale = m_progress->getScale();
        this->addTabs(kPad + kHeaderH + kTabsGap);

        if (!haveData) {
            this->addMessage(rowsTop, fetching ? "Loading the ranking..." : "Couldn't reach Pointercrate", !fetching);
        } else {
            float y = rowsTop;
            for (size_t i = 0; i < m_prows.size(); i++) {
                this->addPlayerRow(i, y);
                y += kPRowStride;
            }
        }
        this->updateProgress();

        if (toTop) {
            m_scroll->scrollToTop();
        } else {
            float minY = std::min(0.f, m_size.height - m_contentH);
            layer->setPositionY(std::clamp(keepY, minY, 0.f));
        }

        if (pc::top100NeedsRefresh() || pc::top100Fetching()) this->fetchTop();
        this->startResolving();
    }

    // One row: rank, icon (placeholder until the GD account is known), name + score line, GD profile + Atlas buttons
    // (ui/PlayerRow, shared with the Players tab). Cached lookups are applied through applyPlayer() right here.
    void ListPage::addPlayerRow(size_t index, float top) {
        auto layer = m_scroll->m_contentLayer;
        float s = m_s;
        auto& r = m_prows[index];
        float rowH = kPRowH * s;
        r.badge = nullptr;

        bool topThree = r.pc.rank >= 1 && r.pc.rank <= 3;
        ui::PlayerRowSpec spec;
        spec.s = s;
        spec.width = kContentW;
        spec.height = kPRowH;
        spec.highlight = topThree;
        spec.name = r.pc.name.empty() ? std::string("Unknown") : r.pc.name;
        spec.tag = static_cast<int>(index);
        spec.target = this;
        spec.onGD = menu_selector(ListPage::onGDProfile);
        spec.onAtlas = menu_selector(ListPage::onAtlasPlayer);
        r.parts = ui::buildPlayerRow(spec);
        auto row = r.parts.row;
        row->setPosition({X(kPad), Y(top + kPRowH)});
        layer->addChild(row, 3);

        if (topThree) {
            auto accent = th::rounded({4.f * s, (kPRowH - 24.f) * s}, th::pal().pillHi);
            accent->setPosition({6.f * s, 12.f * s});
            row->addChild(accent, 2);
        }

        // rank, styled like the level position on demon rows
        auto rank = lab(fmt::format("#{}", r.pc.rank), true, topThree ? 34.f : 26.f, s,
                        topThree ? th::pal().textStrong : th::pal().textDim);
        th::fitWidth(rank, 82.f * s);
        put(row, rank, 58.f * s, rowH / 2.f, 0.5f, 3);

        // initial state: score line, then the cached lookup if there is a fresh one
        ui::setPlayerLine(r.parts, fmt::format("{:.2f} pts", r.pc.score));
        if (auto cached = gdusers::cached(r.gdName)) this->applyPlayer(index, *cached);
    }

    // Updates ONE row in place from a lookup result (icon, sub line, button states). Failed results are ignored here.
    void ListPage::applyPlayer(size_t index, gdusers::Result const& result) {
        if (index >= m_prows.size() || result.status == gdusers::Status::Failed) return;
        auto& r = m_prows[index];
        bool found = result.status == gdusers::Status::Found;
        r.state = found ? PlayerRow::Found : PlayerRow::NotFound;
        if (found) r.player = result.player;

        std::string line = fmt::format("{:.2f} pts", r.pc.score);
        if (!found) line += std::string(kSep) + "GD account not found";
        ui::setPlayerLine(r.parts, line);

        if (!found) return; // buttons stay disabled, placeholder stays
        ui::showPlayer(r.parts, r.player);
        this->addBadge(index);
    }

    // ---- Atlas server badge ---------------------------------------------------------------------------
    // A small Atlas logo right of the name when the player has a profile on the Atlas server (any visibility: public,
    // private or closed entries all come back). Cheap: one GET /v1/profiles per run for the resolved account ids (cached
    // 10 minutes per id); batch loads never create a session.
    void ListPage::addBadge(size_t index) {
        if (index >= m_prows.size()) return;
        auto& r = m_prows[index];
        if (r.badge || !r.parts.row || !r.parts.nameLabel || r.state != PlayerRow::Found) return;
        if (r.player.accountID <= 0 || !server::hasCachedProfile(r.player.accountID)) return;
        auto logo = CCSprite::create("atlasLogo.png"_spr);
        if (!logo) return;
        float d = 22.f * m_s;
        float side = std::max(1.f, logo->getContentSize().width);
        logo->setScale(d / side);
        auto nameLabel = r.parts.nameLabel;
        float nameRight = nameLabel->getPositionX() + nameLabel->getContentSize().width * nameLabel->getScale();
        logo->setPosition({nameRight + 8.f * m_s + d / 2.f, nameLabel->getPositionY()});
        r.parts.row->addChild(logo, 4);
        r.badge = logo;
    }

    void ListPage::refreshBadges() {
        if (m_tab != TabPlayers) return;
        std::vector<int> ids;
        for (auto const& r : m_prows) {
            if (r.state == PlayerRow::Found && r.player.accountID > 0) ids.push_back(r.player.accountID);
        }
        if (ids.empty()) return;
        WeakRef<ListPage> weak = this;
        server::fetchProfiles(std::move(ids), [weak](bool ok) {
            auto self = weak.lock();
            if (!self || !ok || self->m_tab != TabPlayers) return;
            for (size_t i = 0; i < self->m_prows.size(); i++) self->addBadge(i);
        });
    }

    // ---- the lookup queue ---------------------------------------------------------------------------
    // Sequential: one getGJUsers20 request at a time, kRequestGapMs between two, rank order, cached names skipped.
    // Runs only while the Player List tab is shown (rebuild() of any other tab stops it); the timer is a node
    // schedule, so it also pauses while another Atlas scene (viewer) covers this one. Callbacks hold a WeakRef.
    void ListPage::startResolving() {
        if (m_tab != TabPlayers || m_prows.empty()) return;
        m_cursor = 0;
        if (!m_resolving) {
            m_resolving = true;
            m_failStreak = 0;
        }
        if (!m_inFlight) this->scheduleOnce(schedule_selector(ListPage::onResolveTick), 0.05f);
    }

    void ListPage::stopResolving() {
        m_resolving = false;
        this->unschedule(schedule_selector(ListPage::onResolveTick));
        this->updateProgress();
    }

    void ListPage::onResolveTick(float) {
        this->resolveNext();
    }

    void ListPage::resolveNext() {
        if (!m_resolving || m_inFlight || m_tab != TabPlayers) return;
        while (m_cursor < m_prows.size()) {
            size_t i = m_cursor++;
            auto& row = m_prows[i];
            if (row.state != PlayerRow::Pending || row.failed) continue;
            if (auto cached = gdusers::cached(row.gdName)) { // answered meanwhile (duplicate name, older request)
                this->applyPlayer(i, *cached);
                continue;
            }
            if (row.gdName.empty()) {
                gdusers::Result none;
                none.status = gdusers::Status::NotFound;
                this->applyPlayer(i, none);
                continue;
            }
            m_inFlight = true;
            std::string name = row.gdName;
            WeakRef<ListPage> weak = this;
            gdusers::lookup(name, [weak, name](gdusers::Result res) {
                auto self = weak.lock();
                if (!self) return;
                self->m_inFlight = false;
                self->onLookupDone(name, res);
            });
            return;
        }
        // every row looked at
        m_resolving = false;
        this->updateProgress();
        this->refreshBadges();
    }

    void ListPage::onLookupDone(std::string const& name, gdusers::Result const& res) {
        auto key = gdusers::cacheKey(name);
        bool failed = res.status == gdusers::Status::Failed;
        for (size_t i = 0; i < m_prows.size(); i++) {
            auto& row = m_prows[i];
            if (gdusers::cacheKey(row.gdName) != key) continue; // the rows may have been rebuilt meanwhile: match by name
            if (failed) row.failed = true;
            else this->applyPlayer(i, res);
        }
        if (failed) {
            if (++m_failStreak >= 3) { // offline or rate limited: stop instead of hammering; the next rebuild retries
                this->stopResolving();
                return;
            }
        } else {
            m_failStreak = 0;
        }
        this->updateProgress();
        if (m_resolving) this->scheduleOnce(schedule_selector(ListPage::onResolveTick), gdusers::kRequestGapMs / 1000.f);
    }

    // ---- row buttons --------------------------------------------------------------------------------
    void ListPage::onGDProfile(CCObject* sender) {
        size_t i = static_cast<size_t>(static_cast<CCNode*>(sender)->getTag());
        if (i >= m_prows.size() || m_prows[i].state != PlayerRow::Found) return;
        ui::openGDProfile(m_prows[i].player.accountID);
    }

    void ListPage::onAtlasPlayer(CCObject* sender) {
        size_t i = static_cast<size_t>(static_cast<CCNode*>(sender)->getTag());
        if (i >= m_prows.size() || m_prows[i].state != PlayerRow::Found) return;
        // Viewer scene pushed on top of this one; Back pops it and returns here (the page and its rows stay alive).
        AtlasLayer::push(m_prows[i].player);
    }
}
