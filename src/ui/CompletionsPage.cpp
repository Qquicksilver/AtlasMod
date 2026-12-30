#include "CompletionsPage.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "../data/Completions.hpp"
#include "../data/GDDL.hpp"
#include "../data/HardestCheck.hpp"
#include "../data/LevelNames.hpp"
#include "../data/ProfileService.hpp"
#include "../data/Settings.hpp"
#include "../data/SkillRule.hpp"
#include "../data/Skills.hpp"

#include <algorithm>

using namespace geode::prelude;
namespace th = atlas::theme;
namespace rule = atlas::completions::rule;

namespace atlas {
    namespace {
        constexpr float kDesignW = 1080.f;
        constexpr float kPad = 32.f;
        constexpr float kContentW = kDesignW - 2.f * kPad; // 1016
        constexpr float kSortTop = 120.f;
        constexpr float kSegH = 52.f;
        constexpr float kColumnsTop = 190.f;
        constexpr float kColumnsH = 44.f;
        constexpr float kRowsTop = 242.f;
        constexpr float kRowH = 92.f;
        constexpr float kRowStride = 102.f;
        constexpr float kFooterH = 48.f;
        constexpr float kEmptyH = 170.f;

        // columns (x from the row's left edge)
        constexpr float kThumbX = 16.f;
        constexpr float kThumbW = 128.f; // 16:9
        constexpr float kThumbH = 72.f;
        constexpr float kNameX = kThumbX + kThumbW + 16.f;
        constexpr float kNameW = 236.f;
        constexpr float kAttemptsX = 412.f;
        constexpr float kAttemptsW = 110.f;
        constexpr float kNodesX = 538.f;
        constexpr float kNodesW = 342.f;
        constexpr float kCheckCentre = kContentW - 30.f; // the checkbox and the (i) button
        constexpr float kHit = 48.f;                      // touch size of both

        constexpr float kThumbDelay = 0.2f;    // a row must stay this long before its image is requested
        constexpr float kRequestGap = 0.3f;    // seconds between two GDDL requests
        constexpr float kLine = 1.2f;
        constexpr float kSearchW = 360.f;      // the search field, right aligned in the sort row
        constexpr size_t kSearchMax = 30;
        constexpr int kMaxNameFailures = 2;
        constexpr float kNameRetry = 4.f;

        constexpr char const* kSortKey = "completions-sort";
        constexpr char const* kTooltipText = "Toggle on for hacked completions so Atlas can track your skills correctly";

        // One GDDL request at a time for the whole tab, also across pages that were closed meanwhile.
        bool g_requestOut = false;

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

        // A node with a real size, anchored bottom-left (what a child of the scroll content needs).
        CCNode* box(float w, float h) {
            auto node = CCNode::create();
            node->setContentSize({w, h});
            node->setAnchorPoint({0.f, 0.f});
            return node;
        }

        // Outline of a rounded rectangle from line segments, solid or dashed.
        CCNode* outline(CCSize size, float radius, float half, ccColor3B color, bool dashed, float dash) {
            auto draw = CCDrawNode::create();
            draw->setContentSize(size);
            draw->setAnchorPoint({0.f, 0.f});
            float w = size.width, h = size.height;
            float r = std::max(0.f, std::min(radius, std::min(w, h) / 2.f - half));
            auto c = th::c4f(color);

            auto line = [&](CCPoint a, CCPoint b) {
                if (!dashed) return (void)draw->drawSegment(a, b, half, c);
                float dx = b.x - a.x, dy = b.y - a.y;
                float len = std::sqrt(dx * dx + dy * dy);
                if (len <= 0.f) return;
                for (float at = 0.f; at < len; at += 2.f * dash) {
                    float end = std::min(len, at + dash);
                    draw->drawSegment({a.x + dx * at / len, a.y + dy * at / len},
                                      {a.x + dx * end / len, a.y + dy * end / len}, half, c);
                }
            };

            // corner centres counter-clockwise from the top right; each arc covers 90 degrees
            CCPoint const centres[4] = {
                CCPoint{w - half - r, h - half - r}, CCPoint{half + r, h - half - r},
                CCPoint{half + r, half + r}, CCPoint{w - half - r, half + r},
            };
            constexpr int kSteps = 5;
            auto at = [&](int corner, int step) {
                float a = 1.57079633f * (static_cast<float>(corner) + static_cast<float>(step) / kSteps);
                return CCPoint{centres[corner].x + std::cos(a) * r, centres[corner].y + std::sin(a) * r};
            };
            for (int k = 0; k < 4; k++) {
                for (int i = 0; i < kSteps; i++) draw->drawSegment(at(k, i), at(k, i + 1), half, c);
                line(at(k, kSteps), at((k + 1) % 4, 0));
            }
            return draw;
        }

        CCNode* placeholder(CCSize size) {
            auto node = box(size.width, size.height);
            node->addChild(th::rect(size, th::pal().inset), 0);
            return node;
        }

        // 26 x 26 checkbox inside a kHit x kHit button sprite.
        CCNode* checkbox(bool checked, float s) {
            auto node = CCNode::create();
            node->setContentSize({kHit * s, kHit * s});
            float side = 26.f * s, b = 2.f * s;
            float o = (kHit * s - side) / 2.f;
            auto outer = th::rounded({side, side}, checked ? th::pal().textStrong : th::pal().radioOff);
            outer->setPosition({o, o});
            node->addChild(outer, 0);
            if (checked) {
                auto draw = CCDrawNode::create(); // drawn: the font has no check mark
                auto ink = th::c4f(th::pal().column);
                auto at = [&](float x, float y) { return CCPoint{o + x * side, o + y * side}; };
                draw->drawSegment(at(0.22f, 0.50f), at(0.41f, 0.31f), 1.7f * s, ink);
                draw->drawSegment(at(0.41f, 0.31f), at(0.79f, 0.69f), 1.7f * s, ink);
                node->addChild(draw, 1);
            } else {
                auto inner = th::rounded({side - 2.f * b, side - 2.f * b}, th::pal().inset);
                inner->setPosition({o + b, o + b});
                node->addChild(inner, 1);
            }
            return node;
        }
    }

    CompletionsPage* CompletionsPage::create(CCSize size, float unit) {
        auto ret = new CompletionsPage();
        if (ret->init(size, unit)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool CompletionsPage::init(CCSize size, float unit) {
        if (!CCNode::init()) return false;
        (void)unit;
        m_size = size;
        m_s = size.width / kDesignW;
        m_contentH = size.height;
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});
        this->addChild(th::pageBackground(size), 0);
        m_scroll = ui::makeScroll(this, size, {0.f, 0.f}, 1, 4.f);

        auto saved = Mod::get()->getSavedValue<int64_t>(kSortKey, static_cast<int64_t>(rule::Sort::Difficulty));
        m_sort = saved == static_cast<int64_t>(rule::Sort::Abc) ? rule::Sort::Abc : rule::Sort::Difficulty;

        this->loadDemons();
        this->sortItems();
        m_view = this->filtered();
        m_nameRevision = levelnames::revision();
        this->buildTop();
        m_body = CCNode::create();
        m_body->setAnchorPoint({0.f, 0.f});
        m_scroll->m_contentLayer->addChild(m_body, 3);
        this->rebuild(false);
        this->scheduleUpdate();
        return true;
    }

    void CompletionsPage::loadDemons() {
        auto list = pointercrate::cachedList();
        m_tiers = gddl::cachedTiers();
        m_ratings = gddl::cachedRatings();
        for (auto& d : profile::localDemons()) {
            Item item;
            if (auto it = list.find(d.levelID); it != list.end()) {
                item.pcPosition = it->second.position;
                item.thumbUrl = it->second.thumbnail;
            }
            if (item.thumbUrl.empty()) {
                item.thumbUrl = fmt::format("https://levelthumbs.prevter.me/thumbnail/{}/small", d.levelID);
            }
            item.lower = rule::asciiLower(d.name);
            item.demon = std::move(d);
            m_items.push_back(std::move(item));
        }
    }

    void CompletionsPage::sortItems() {
        std::vector<std::pair<rule::SortItem, size_t>> order;
        order.reserve(m_items.size());
        for (size_t i = 0; i < m_items.size(); i++) {
            auto const& item = m_items[i];
            int id = item.demon.levelID;
            int tier = 0;
            std::optional<double> exact;
            if (auto it = m_tiers.find(id); it != m_tiers.end()) tier = it->second;
            if (auto it = m_ratings.find(id); it != m_ratings.end()) exact = it->second;
            rule::SortItem key;
            key.name = item.demon.name;
            key.key = profile::rankKey(item.pcPosition, tier, exact, item.demon.difficulty);
            key.levelID = id;
            key.disabled = completions::isDisabled(id);
            order.emplace_back(std::move(key), i);
        }
        std::sort(order.begin(), order.end(), [this](auto const& a, auto const& b) {
            return rule::before(a.first, b.first, m_sort);
        });
        std::vector<Item> sorted;
        sorted.reserve(m_items.size());
        for (auto const& entry : order) sorted.push_back(std::move(m_items[entry.second]));
        m_items = std::move(sorted);
    }

    std::vector<size_t> CompletionsPage::filtered() const {
        std::vector<size_t> out;
        out.reserve(m_items.size());
        for (size_t i = 0; i < m_items.size(); i++) {
            if (rule::matches(m_items[i].lower, m_items[i].demon.levelID, m_query)) out.push_back(i);
        }
        return out;
    }

    // Title, subtitle, sort control and search field. Built once: the field must keep its focus and text.
    // m_top covers the content from the top down to the column titles.
    void CompletionsPage::buildTop() {
        float s = m_s;
        auto L = [&](float fromTop) { return (kColumnsTop - fromTop) * s; };

        m_top = box(m_size.width, kColumnsTop * s);
        m_scroll->m_contentLayer->addChild(m_top, 4);

        put(m_top, lab("Completions", true, 30.f, s, th::pal().textStrong), X(kPad), L(kPad + 18.f), 0.f, 5);
        m_sub = put(m_top, lab(" ", false, 13.f, s, th::pal().textSub), X(kPad), L(kPad + 50.f), 0.f, 5);
        m_subScale = m_sub->getScale();

        float centre = kSortTop + kSegH / 2.f;
        put(m_top, lab("Sort by", false, 13.f, s, th::pal().textSub), X(kPad), L(centre), 0.f, 5);

        m_sortBox = box(m_size.width, kColumnsTop * s);
        m_top->addChild(m_sortBox, 3);
        this->buildSort();

        if (m_items.empty()) return; // nothing to search

        // TextInput is 30 units high: built at the matching width, then scaled to the design height.
        float k = kSegH * s / 30.f;
        m_input = th::textInput(kSearchW * s / k, "Search name or ID");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(kSearchMax);
        m_input->setScale(k);
        m_input->setPosition({X(kPad + kContentW - kSearchW / 2.f), L(centre)});
        WeakRef<CompletionsPage> weak = this;
        m_input->setCallback([weak](std::string const& typed) {
            auto self = weak.lock();
            if (!self) return;
            auto key = rule::searchKey(typed);
            if (self->m_clear) self->m_clear->setVisible(!typed.empty());
            if (key == self->m_query) return;
            self->m_query = std::move(key);
            self->m_queryDirty = true; // applied in update()
        });
        m_top->addChild(m_input, 5);

        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({m_size.width, kColumnsTop * s});
        m_top->addChild(menu, 6);
        auto face = CCNode::create();
        face->setContentSize({kHit * s, kHit * s});
        auto x = lab("x", true, 16.f, s, th::pal().textHi);
        x->setPosition({kHit * s / 2.f, kHit * s / 2.f});
        face->addChild(x, 1);
        auto clear = CCMenuItemSpriteExtra::create(face, this, menu_selector(CompletionsPage::onClearSearch));
        clear->setPosition({X(kPad + kContentW - kSearchW - kHit / 2.f - 4.f), L(centre)});
        clear->setVisible(false);
        menu->addChild(clear);
        m_clear = clear;
    }

    void CompletionsPage::buildSort() {
        float s = m_s;
        m_sortBox->removeAllChildrenWithCleanup(true);

        auto measure = lab("Sort by", false, 13.f, s, th::pal().textSub);
        float trackX = kPad + labW(measure) / s + 12.f;
        constexpr float kSegW[2] = {96.f, 124.f};
        float trackW = 4.f + kSegW[0] + 4.f + kSegW[1] + 4.f;
        auto track = th::panel({trackW * s, kSegH * s}, th::pal().track, th::pal().border);
        track->setPosition({X(trackX), (kColumnsTop - kSortTop - kSegH) * s});
        m_sortBox->addChild(track, 3);
        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({trackW * s, kSegH * s});
        track->addChild(menu, 2);

        float segX = 4.f;
        char const* names[2] = {"Abc", "Difficulty"};
        for (int i = 0; i < 2; i++) {
            bool selected = i == static_cast<int>(m_sort);
            CCSize size{kSegW[i] * s, 44.f * s};
            auto node = CCNode::create();
            node->setContentSize(size);
            if (selected) node->addChild(th::accentOutline(size), 0);
            auto label = lab(names[i], true, 14.f, s, selected ? th::pal().heading : th::pal().textDim);
            th::fitWidth(label, size.width - 8.f * s);
            label->setPosition({size.width / 2.f, size.height / 2.f});
            node->addChild(label, 1);
            auto btn = CCMenuItemSpriteExtra::create(node, this, menu_selector(CompletionsPage::onSort));
            btn->setTag(i);
            btn->setPosition({(segX + kSegW[i] / 2.f) * s, kSegH * s / 2.f});
            menu->addChild(btn);
            segX += kSegW[i] + 4.f;
        }
    }

    void CompletionsPage::rebuild(bool keepScroll) {
        float fromTop = keepScroll ? m_scroll->getScrollFromTop() : 0.f;

        float total = kRowsTop;
        if (m_view.empty()) total += kEmptyH;
        else total += m_view.size() * kRowStride - (kRowStride - kRowH);
        total += kFooterH + kPad;
        m_contentH = std::max(total * m_s, m_size.height);

        int disabled = 0;
        for (auto const& item : m_items) disabled += completions::isDisabled(item.demon.levelID) ? 1 : 0;
        auto sub = rule::subtitle(static_cast<int>(m_items.size()), disabled);
        if (!m_query.empty()) sub += " - " + rule::matchText(m_view.size());
        m_sub->setString(sub.c_str());
        m_sub->setScale(m_subScale);
        th::fitWidth(m_sub, kContentW * m_s);

        auto layer = m_scroll->m_contentLayer;
        m_rows.clear();
        m_tooltip = nullptr;
        m_body->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});
        // real sizes and positions before the scroll: the content layer hides children that are outside the view
        m_body->setContentSize({m_size.width, m_contentH});
        m_top->setPosition({0.f, Y(kColumnsTop)});
        m_scroll->scrollToFromTop(fromTop); // clamped to the content

        this->addBody();
        this->syncRows();
    }

    void CompletionsPage::addBody() {
        auto layer = m_body;
        float s = m_s;

        if (m_view.empty()) {
            auto panel = th::panel({kContentW * s, kEmptyH * s});
            panel->setPosition({X(kPad), Y(kRowsTop + kEmptyH)});
            layer->addChild(panel, 3);
            put(panel, lab(m_items.empty() ? "No beaten demons yet" : "No demons match", true, 16.f, s, th::pal().textMuted), kContentW * s / 2.f,
                kEmptyH * s / 2.f, 0.5f, 2);
            return;
        }

        // ---- column titles ----
        float y = kColumnsTop + kColumnsH / 2.f;
        put(layer, lab("Demon", false, 12.f, s, th::pal().textSub), X(kPad + kThumbX), Y(y), 0.f, 5);
        put(layer, lab("Attempts", false, 12.f, s, th::pal().textSub), X(kPad + kAttemptsX), Y(y), 0.f, 5);
        put(layer, lab("Web nodes", false, 12.f, s, th::pal().textSub), X(kPad + kNodesX), Y(y), 0.f, 5);
        put(layer, lab("Disable", false, 12.f, s, th::pal().textSub), X(kPad + kCheckCentre - 20.f), Y(y), 1.f, 5);

        auto infoMenu = ui::ScrollMenu::create();
        infoMenu->setPosition({0.f, 0.f});
        infoMenu->setContentSize({m_size.width, kColumnsH * s});
        auto holder = box(m_size.width, kColumnsH * s);
        holder->setPosition({0.f, Y(kColumnsTop + kColumnsH)});
        holder->addChild(infoMenu);
        layer->addChild(holder, 6);

        auto icon = CCNode::create();
        icon->setContentSize({kHit * s, kHit * s});
        auto circle = CCDrawNode::create();
        circle->drawCircle({kHit * s / 2.f, kHit * s / 2.f}, 10.f * s, ccc4f(0.f, 0.f, 0.f, 0.f), std::max(0.4f, 0.75f * s),
                           th::c4f(th::pal().text), 32);
        icon->addChild(circle, 0);
        auto letter = lab("i", true, 12.f, s, th::pal().textStrong);
        letter->setPosition({kHit * s / 2.f, kHit * s / 2.f});
        icon->addChild(letter, 1);
        auto info = CCMenuItemSpriteExtra::create(icon, this, menu_selector(CompletionsPage::onInfo));
        info->setPosition({X(kPad + kCheckCentre), kColumnsH * s / 2.f});
        infoMenu->addChild(info);

        // ---- footer ----
        float rowsEnd = kRowsTop + m_view.size() * kRowStride - (kRowStride - kRowH);
        auto foot = put(layer, lab("Web nodes are the 3 skills a demon can affect. Disabled demons move to the bottom.",
                                   false, 12.f, s, th::pal().textSub),
                        X(kPad), Y(rowsEnd + 26.f), 0.f, 5);
        th::fitWidth(foot, kContentW * s);
    }

    // ---- tooltip of the (i) button ---------------------------------------------------------
    void CompletionsPage::addTooltip() {
        float s = m_s;
        constexpr float kW = 330.f, kH = 64.f;
        float right = kPad + kContentW;
        float top = kColumnsTop + kColumnsH + 10.f; // below the (i) button, clear of the search field

        auto tip = box(kW * s, kH * s);
        // always opaque, also over the reactive background: it covers the first row
        tip->addChild(th::rounded({kW * s, kH * s}, th::pal().borderHi), 0);
        float b = std::max(0.5f, s);
        auto fill = th::rounded({kW * s - 2.f * b, kH * s - 2.f * b}, th::pal().inset);
        fill->setPosition({b, b});
        tip->addChild(fill, 1);

        // small arrow up to the (i) button
        float ax = (kCheckCentre + kPad - (right - kW)) * s;
        auto arrow = CCDrawNode::create();
        CCPoint points[3] = {{ax - 7.f * s, kH * s - b}, {ax, kH * s + 7.f * s}, {ax + 7.f * s, kH * s - b}};
        arrow->drawPolygon(points, 3, th::c4f(th::pal().inset), std::max(0.3f, 0.5f * s), th::c4f(th::pal().borderHi));
        tip->addChild(arrow, 2);

        // two lines, split by hand (the text is fixed)
        std::string text = kTooltipText;
        auto cut = text.find(" so Atlas");
        std::string lines[2] = {text.substr(0, cut), text.substr(cut + 1)};
        for (int i = 0; i < 2; i++) {
            auto l = put(tip, lab(lines[i], false, 13.f, s, th::pal().textHi), 14.f * s, (kH - 21.f - i * 20.f) * s, 0.f, 3);
            th::fitWidth(l, (kW - 28.f) * s);
        }

        // A button in a FloatingMenu: it swallows the touch (nothing behind reacts) and closes the tooltip.
        auto menu = ui::FloatingMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({m_size.width, m_contentH});
        auto item = CCMenuItemSpriteExtra::create(tip, this, menu_selector(CompletionsPage::onCloseTooltip));
        item->setPosition({X(right - kW / 2.f), Y(top + kH / 2.f)});
        menu->addChild(item);
        m_body->addChild(menu, 20);
        m_tooltip = menu;
        m_tooltipScroll = m_scroll->getScrollFromTop();
    }

    void CompletionsPage::removeTooltip() {
        if (!m_tooltip) return;
        m_tooltip->removeFromParentAndCleanup(true);
        m_tooltip = nullptr;
    }

    // ---- the virtual rows ------------------------------------------------------------------
    // Creates the rows that came into view and removes the ones that left it.
    void CompletionsPage::syncRows() {
        auto range = rule::visibleRows(m_scroll->getScrollFromTop(), m_size.height, kRowsTop * m_s, kRowStride * m_s,
                                       m_view.size(), 2);
        for (auto it = m_rows.begin(); it != m_rows.end();) {
            if (it->first < range.first || it->first >= range.last) {
                it->second.node->removeFromParentAndCleanup(true);
                it = m_rows.erase(it);
            } else {
                ++it;
            }
        }
        for (size_t i = range.first; i < range.last; i++) {
            if (!m_rows.contains(i)) this->buildRow(i);
        }
    }

    void CompletionsPage::buildRow(size_t index) {
        float s = m_s;
        auto const& item = m_items[m_view[index]];
        bool disabled = completions::isDisabled(item.demon.levelID);
        CCSize size{kContentW * s, kRowH * s};

        Row row;
        row.node = box(size.width, size.height);
        row.node->setPosition({X(kPad), Y(kRowsTop + index * kRowStride + kRowH)});
        if (disabled) {
            // no card: the page shows through, with a dashed border
            row.node->addChild(outline(size, 14.f * s, std::max(0.4f, 0.6f * s), th::pal().borderStrong, true, 6.f * s), 0);
        } else {
            row.node->addChild(th::panel(size, th::pal().panel, th::pal().border), 0);
        }

        row.thumbBox = placeholder({kThumbW * s, kThumbH * s});
        row.thumbBox->setPosition({kThumbX * s, (kRowH - kThumbH) / 2.f * s});
        row.node->addChild(row.thumbBox, 2);
        if (disabled) {
            auto shade = th::rect({kThumbW * s, kThumbH * s}, th::pal().column, 150);
            shade->setPosition(row.thumbBox->getPosition());
            row.node->addChild(shade, 3);
        }

        GLubyte fade = disabled ? 150 : 255;
        auto attempts = lab(rule::thousands(item.demon.attempts), true, 14.f, s, th::pal().textHi);
        attempts->setOpacity(fade);
        th::fitWidth(put(row.node, attempts, kAttemptsX * s, size.height / 2.f), kAttemptsW * s);

        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize(size);
        row.node->addChild(menu, 6);
        auto btn = CCMenuItemSpriteExtra::create(checkbox(disabled, s), this, menu_selector(CompletionsPage::onToggle));
        btn->setTag(item.demon.levelID);
        btn->setPosition({kCheckCentre * s, size.height / 2.f});
        menu->addChild(btn);

        this->fillInfo(index, row);
        m_body->addChild(row.node, 3);
        m_rows.emplace(index, row);
    }

    // The name, the meta line ("Insane Demon - GDDL Tier 16") and the web node pills of one row, from the cache.
    void CompletionsPage::fillInfo(size_t index, Row& row) {
        float s = m_s;
        auto const& item = m_items[m_view[index]];
        int id = item.demon.levelID;
        bool disabled = completions::isDisabled(id);

        if (row.info) row.info->removeFromParentAndCleanup(true);
        row.info = box(kContentW * s, kRowH * s);
        row.node->addChild(row.info, 4);

        std::string title = item.demon.name;
        if (title.empty()) title = this->namePending(id) ? "Loading name..." : fmt::format("Level {}", id);
        auto name = lab(title, true, 18.f, s, item.demon.name.empty() ? th::pal().textMuted : th::pal().textStrong);
        name->setOpacity(disabled ? 150 : 255);
        th::fitWidth(put(row.info, name, kNameX * s, (kRowH - 36.f) * s), kNameW * s);

        auto tier = m_tiers.find(id);
        std::string meta = profile::difficultyName(item.demon.difficulty);
        if (tier != m_tiers.end() && tier->second > 0) meta += fmt::format(" - GDDL Tier {}", tier->second);
        auto metaLabel = lab(meta, false, 12.f, s, th::pal().textSub);
        metaLabel->setOpacity(disabled ? 150 : 255);
        th::fitWidth(put(row.info, metaLabel, kNameX * s, (kRowH - 60.f) * s), kNameW * s);

        // The demon's own skills: they never change when something is disabled.
        std::vector<int> axes;
        std::string note;
        auto const& tags = gddl::cachedTags();
        if (auto it = tags.find(id); it != tags.end()) {
            axes = skills::rule::webAxes(skills::axisTags(), it->second);
            if (axes.empty()) note = "None";
        } else if (tier != m_tiers.end() && tier->second <= 0) {
            note = "None"; // GDDL has no tier for it, so no tags either
        } else if (gddl::tierFailed(id) || gddl::tagsFailed(id) || m_failures >= gddl::kMaxConsecutiveFailures) {
            note = "Unknown";
        } else {
            note = "Loading...";
        }

        if (!note.empty()) {
            put(row.info, lab(note, false, 12.f, s, th::pal().textMuted), kNodesX * s, kRowH * s / 2.f);
            return;
        }

        // pills, shrunk together when three long names do not fit
        std::vector<CCLabelBMFont*> labels;
        float total = 0.f;
        for (int axis : axes) {
            auto l = lab(skills::kAxes[axis].name, true, 11.f, s, disabled ? th::pal().textMuted : th::pal().heading);
            labels.push_back(l);
            total += labW(l) + 22.f * s;
        }
        float gap = 6.f * s;
        float room = kNodesW * s - gap * static_cast<float>(labels.size() - 1);
        float shrink = total > room ? room / total : 1.f;

        float x = kNodesX * s;
        float h = 26.f * s;
        for (auto l : labels) {
            l->setScale(l->getScale() * shrink);
            float w = labW(l) + 22.f * s * shrink;
            auto pill = outline({w, h}, h / 2.f, std::max(0.4f, 0.75f * s),
                                disabled ? th::pal().borderStrong : th::pal().textDim, disabled, 3.f * s);
            pill->setPosition({x, (kRowH * s - h) / 2.f});
            row.info->addChild(pill, 0);
            put(row.info, l, x + w / 2.f, kRowH * s / 2.f, 0.5f, 1);
            x += w + gap;
        }
    }

    void CompletionsPage::addThumb(size_t index, Row& row) {
        row.thumbAdded = true;
        if (!settings::thumbnails()) return; // setting off: nothing is requested
        float s = m_s;
        CCSize size{kThumbW * s, kThumbH * s};
        auto thumb = LazySprite::create(size, false);
        thumb->setAutoResize(true);
        thumb->setPosition({size.width / 2.f, size.height / 2.f});
        thumb->loadFromUrl(m_items[m_view[index]].thumbUrl);
        row.thumbBox->addChild(thumb, 1);
    }

    void CompletionsPage::refreshRow(int levelID) {
        for (auto& [index, row] : m_rows) {
            if (m_items[m_view[index]].demon.levelID == levelID) this->fillInfo(index, row);
        }
    }

    // ---- names GD's save no longer has -----------------------------------------------------
    bool CompletionsPage::namePending(int levelID) const {
        if (!levelnames::asked(levelID)) return m_nameFailures < kMaxNameFailures;
        // GD has no name: GDDL is asked while the row is on screen
        return levelnames::missing(levelID) && !profile::levelNameKnown(levelID) &&
               m_failures < gddl::kMaxConsecutiveFailures;
    }

    // Rows on screen first, then everything else in list order, 10 per request.
    void CompletionsPage::fetchNames() {
        std::vector<int> ids;
        auto want = [&](Item const& item) {
            if (item.demon.name.empty() && !levelnames::asked(item.demon.levelID)) ids.push_back(item.demon.levelID);
        };
        auto range = rule::visibleRows(m_scroll->getScrollFromTop(), m_size.height, kRowsTop * m_s, kRowStride * m_s,
                                       m_view.size(), 0);
        for (size_t i = range.first; i < range.last && ids.size() < 10; i++) want(m_items[m_view[i]]);
        for (size_t i = 0; i < m_items.size() && ids.size() < 10; i++) want(m_items[i]); // fetch() drops doubles
        if (ids.empty()) return;

        WeakRef<CompletionsPage> weak = this;
        levelnames::fetch(ids, [weak](levelnames::Outcome outcome) {
            auto self = weak.lock();
            if (!self) return;
            if (outcome == levelnames::Outcome::Answered) {
                self->m_nameFailures = 0;
                return;
            }
            self->m_nameFailures++;
            self->m_nameWait = kNameRetry;
            if (self->m_nameFailures >= kMaxNameFailures) { // "Loading name..." -> "Level <id>"
                for (auto& [index, row] : self->m_rows) self->fillInfo(index, row);
            }
        });
    }

    // Rows are redrawn where they are; the order only changes once, when the whole pass is done and sorted by Abc.
    void CompletionsPage::applyNames() {
        m_nameRevision = levelnames::revision();
        bool pass = false; // still something to ask GD for
        for (auto& item : m_items) {
            if (!item.demon.name.empty()) continue;
            auto name = levelnames::remembered(item.demon.levelID);
            if (name.empty()) {
                pass = pass || !levelnames::asked(item.demon.levelID);
                continue;
            }
            item.lower = rule::asciiLower(name);
            item.demon.name = std::move(name);
            m_namesChanged = true;
        }

        if (m_namesChanged && !pass && !m_resorted && m_sort == rule::Sort::Abc) {
            m_resorted = true;
            this->sortItems();
            m_view = this->filtered();
            this->rebuild(true);
            return;
        }
        if (auto view = this->filtered(); view != m_view) { // a new name matches the search
            m_view = std::move(view);
            this->rebuild(true);
            return;
        }
        for (auto& [index, row] : m_rows) this->fillInfo(index, row);
    }

    void CompletionsPage::update(float dt) {
        if (m_queryDirty) {
            m_queryDirty = false;
            m_view = this->filtered();
            this->rebuild(false); // a new query starts at the top
        }
        // scrolled out of view the field cannot see a click elsewhere: give the keyboard back
        if (m_input && m_input->isFocused() && m_scroll->getScrollFromTop() > kColumnsTop * m_s) m_input->unfocus();
        if (levelnames::revision() != m_nameRevision) this->applyNames();
        if (m_nameWait > 0.f) m_nameWait -= dt;
        else if (m_nameFailures < kMaxNameFailures && levelnames::ready()) this->fetchNames();

        if (m_tooltip && std::abs(m_scroll->getScrollFromTop() - m_tooltipScroll) > 0.5f) this->removeTooltip();
        this->syncRows();
        for (auto& [index, row] : m_rows) {
            row.age += dt;
            if (!row.thumbAdded && row.age >= kThumbDelay) this->addThumb(index, row);
        }
        if (m_wait > 0.f) m_wait -= dt;
        else this->fetchNext();
    }

    // ---- GDDL: rows on screen only, one request at a time ----------------------------------
    void CompletionsPage::fetchNext() {
        if (g_requestOut || m_failures >= gddl::kMaxConsecutiveFailures || m_view.empty()) return;
        auto range = rule::visibleRows(m_scroll->getScrollFromTop(), m_size.height, kRowsTop * m_s, kRowStride * m_s,
                                       m_view.size(), 0);
        auto const& tags = gddl::cachedTags();
        for (size_t i = range.first; i < range.last; i++) {
            int id = m_items[m_view[i]].demon.levelID;
            auto tier = m_tiers.find(id);
            bool needTier = tier == m_tiers.end() && !gddl::tierFailed(id);
            bool needTags = tier != m_tiers.end() && tier->second > 0 && !tags.contains(id) && !gddl::tagsFailed(id);
            bool needName = m_items[m_view[i]].demon.name.empty() && levelnames::missing(id) && !profile::levelNameKnown(id);
            if (!needTier && !needTags && !needName) continue;

            auto row = m_rows.find(i);
            if (row == m_rows.end() || row->second.age < kThumbDelay) return; // still scrolling past

            g_requestOut = true;
            WeakRef<CompletionsPage> weak = this;
            auto done = [weak, id](bool ok) {
                g_requestOut = false;
                if (auto self = weak.lock()) self->onFetched(id, ok);
            };
            if (needTier) {
                gddl::fetchTier(id, std::move(done));
            } else if (needTags) {
                gddl::fetchTags(id, std::move(done));
            } else {
                // not on GD any more: GDDL's name for it (same request as AtlasServer resolveLevels)
                gddl::SearchParams params;
                params.minID = id;
                params.maxID = id;
                params.limit = 10;
                gddl::searchLevels(params, [done = std::move(done), id](bool ok, std::vector<gddl::SearchHit> hits) {
                    if (ok) {
                        std::string found;
                        for (auto const& hit : hits) {
                            if (hit.id == id) found = hit.name;
                        }
                        profile::rememberLevelName(id, found); // "" = GDDL has none either
                    }
                    done(ok);
                });
            }
            return;
        }
    }

    void CompletionsPage::onFetched(int levelID, bool ok) {
        if (ok) {
            m_failures = 0;
            m_wait = kRequestGap;
            m_tiers = gddl::cachedTiers();
            m_ratings = gddl::cachedRatings();
            hardest::invalidate();
        } else {
            m_failures++;
            m_wait = static_cast<float>(2 << m_failures); // 4 s, 8 s, then this page stops asking
        }
        if (m_failures >= gddl::kMaxConsecutiveFailures) {
            for (auto& [index, row] : m_rows) this->fillInfo(index, row); // "Loading..." -> "Unknown"
        } else {
            this->refreshRow(levelID);
        }
    }

    // ---- buttons ----------------------------------------------------------------------------
    void CompletionsPage::onSort(CCObject* sender) {
        auto sort = static_cast<CCNode*>(sender)->getTag() == 0 ? rule::Sort::Abc : rule::Sort::Difficulty;
        if (sort == m_sort) return;
        m_sort = sort;
        Mod::get()->setSavedValue<int64_t>(kSortKey, static_cast<int64_t>(sort));
        // Sorted and rebuilt one frame later, together: the existing rows index into m_items through m_view.
        WeakRef<CompletionsPage> weak = this;
        geode::queueInMainThread([weak] {
            auto self = weak.lock();
            if (!self) return;
            self->sortItems();
            self->m_view = self->filtered();
            self->buildSort();
            self->rebuild(true);
        });
    }

    void CompletionsPage::onInfo(CCObject*) {
        if (m_tooltip) this->removeTooltip();
        else this->addTooltip();
    }

    void CompletionsPage::onCloseTooltip(CCObject*) {
        // Removing the menu inside its own callback is not safe: one frame later.
        WeakRef<CompletionsPage> weak = this;
        geode::queueInMainThread([weak] {
            if (auto self = weak.lock()) self->removeTooltip();
        });
    }

    void CompletionsPage::onClearSearch(CCObject*) {
        m_input->setString(""); // no callback
        if (m_clear) m_clear->setVisible(false);
        if (m_query.empty()) return;
        m_query.clear();
        m_queryDirty = true;
    }

    void CompletionsPage::onToggle(CCObject* sender) {
        int id = static_cast<CCNode*>(sender)->getTag();
        completions::setDisabled(id, !completions::isDisabled(id));
        WeakRef<CompletionsPage> weak = this;
        geode::queueInMainThread([weak] {
            auto self = weak.lock();
            if (!self) return;
            self->sortItems();
            self->m_view = self->filtered();
            self->rebuild(true);
        });
    }
}
