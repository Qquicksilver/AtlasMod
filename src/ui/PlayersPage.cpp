#include "PlayersPage.hpp"
#include "AtlasLayer.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "../data/AtlasServer.hpp"
#include "../data/Pointercrate.hpp"
#include "../data/Text.hpp"

#include <algorithm>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // ---- constants (1080-wide design space, multiplied by s = pageWidth / 1080) ---------
    namespace {
        constexpr float kDesignW = 1080.f;
        constexpr float kPad = 32.f;
        constexpr float kContentW = kDesignW - 2.f * kPad; // 1016
        constexpr float kSearchTop = 102.f;
        constexpr float kSearchH = 44.f;
        constexpr float kButtonW = 150.f;
        constexpr float kTopH = kSearchTop + kSearchH + 16.f;
        constexpr float kResultH = 112.f;
        constexpr float kMessageH = 112.f;
        constexpr float kGap = 24.f;
        constexpr float kRecentHeadH = 34.f;
        constexpr float kEmptyH = 90.f;
        constexpr float kRowH = 76.f;
        constexpr float kRowStride = 86.f;
        constexpr float kLine = 1.2f;       // design sizes are CSS-like font sizes; labelPx wants a line height
        constexpr size_t kNameMax = 20;     // GD user names are shorter than this

        CCLabelBMFont* lab(std::string const& t, bool bold, float px, float s, ccColor3B color) {
            return th::labelPx(t, bold ? th::fontBold() : th::fontText(), px * kLine, s, color);
        }

        CCLabelBMFont* put(CCNode* parent, CCLabelBMFont* l, float x, float y, float ax = 0.f, int z = 4) {
            l->setAnchorPoint({ax, 0.5f});
            l->setPosition({x, y});
            parent->addChild(l, z);
            return l;
        }

        std::string trimmed(std::string const& s) {
            auto a = s.find_first_not_of(' ');
            if (a == std::string::npos) return "";
            return s.substr(a, s.find_last_not_of(' ') - a + 1);
        }

        std::string statsLine(profile::ViewedPlayer const& p) {
            return fmt::format("Stars {} - Demons {} - Moons {}", p.stars, p.demons, p.moons);
        }

        // Same wording as the Profile page's viewer mode.
        std::string atlasText(server::ProfileResult const& r) {
            switch (r.status) {
                case server::Lookup::Found:
                    if (r.profile.limited) {
                        return r.profile.visibility == "closed" ? "This profile is closed" : "This profile is private";
                    }
                    return r.profile.visibility == "private" ? "Private profile - visible to friends" : "Has an Atlas profile";
                case server::Lookup::NotFound: return "Player Has Not Installed Atlas Yet...";
                default: return "Could not reach the Atlas server";
            }
        }
    }

    // ---- lifecycle ----------------------------------------------------------------------
    PlayersPage* PlayersPage::create(CCSize size, float unit) {
        auto ret = new PlayersPage();
        if (ret->init(size, unit)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool PlayersPage::init(CCSize size, float unit) {
        if (!CCNode::init()) return false;
        (void)unit;
        m_size = size;
        m_s = size.width / kDesignW;
        m_contentH = size.height;
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        this->addChild(th::pageBackground(size), 0);
        m_scroll = ui::makeScroll(this, size, {0.f, 0.f}, 1, 4.f);

        this->buildTop();
        this->rebuild(true);
        return true;
    }

    void PlayersPage::buildTop() {
        float s = m_s;
        float w = m_size.width, h = kTopH * s;
        auto L = [&](float fromTop) { return (kTopH - fromTop) * s; };

        m_top = CCNode::create(); // real content size, as every direct child of the content layer needs
        m_top->setContentSize({w, h});
        m_top->setAnchorPoint({0.f, 0.f});
        m_scroll->m_contentLayer->addChild(m_top, 4);

        put(m_top, lab("Players", true, 30.f, s, th::pal().textStrong), X(kPad), L(kPad + 15.f), 0.f, 5);
        put(m_top, lab("Look up any Geometry Dash player", false, 13.f, s, th::pal().textSub), X(kPad), L(kPad + 43.f), 0.f, 5);

        // TextInput is 30 units high: built at the matching width, then scaled to the design height.
        float inputW = kContentW - kButtonW - 12.f;
        float k = kSearchH * s / 30.f;
        m_input = th::textInput(inputW * s / k, "Search a player by name");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(kNameMax);
        m_input->setScale(k);
        m_input->setPosition({X(kPad + inputW / 2.f), L(kSearchTop + kSearchH / 2.f)});
        WeakRef<PlayersPage> weak = this;
        m_input->setEnterCallback([weak](std::string const&) {
            if (auto self = weak.lock()) self->search();
        });
        m_top->addChild(m_input, 5);

        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({w, h});
        m_top->addChild(menu, 6);
        auto btn = th::gradientButton({kButtonW * s, kSearchH * s}, "Search", this, menu_selector(PlayersPage::onSearch));
        btn->setPosition({X(kDesignW - kPad - kButtonW / 2.f), L(kSearchTop + kSearchH / 2.f)});
        menu->addChild(btn);
    }

    void PlayersPage::rebuildLater(bool toTop) {
        // Used from button callbacks: rebuilding removes the pressed button, so wait one frame.
        WeakRef<PlayersPage> weak = this;
        geode::queueInMainThread([weak, toTop] {
            if (auto self = weak.lock()) self->rebuild(toTop);
        });
    }

    void PlayersPage::rebuild(bool toTop) {
        float s = m_s;
        auto entries = recent::load();

        // ---- layout ----
        float resultH = 0.f;
        if (m_state == Search::Found) resultH = kResultH + kGap;
        else if (m_state != Search::Idle) resultH = kMessageH + kGap;
        float listH = entries.empty() ? kEmptyH : entries.size() * kRowStride - (kRowStride - kRowH);
        float total = kTopH + resultH + kRecentHeadH + listH + kPad;
        m_contentH = std::max(total * s, m_size.height);

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        m_atlasLabel = nullptr;
        m_rows.clear();
        if (m_body) m_body->removeFromParentAndCleanup(true);
        layer->setContentSize({m_size.width, m_contentH});
        m_top->setPosition({0.f, Y(kTopH)});

        // The body covers the whole content layer (a 0x0 node would be hidden by the ScrollLayer's culling).
        m_body = CCNode::create();
        m_body->setContentSize({m_size.width, m_contentH});
        m_body->setAnchorPoint({0.f, 0.f});
        m_body->setPosition({0.f, 0.f});
        layer->addChild(m_body, 3);

        float y = kTopH;
        if (m_state != Search::Idle) y += this->addResult(y) + kGap;

        // ---- Recent ----
        put(m_body, lab("Recent", true, 16.f, s, th::pal().textHi), X(kPad), Y(y + 13.f));
        if (!entries.empty()) {
            auto menu = ui::ScrollMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setContentSize({m_size.width, m_contentH});
            m_body->addChild(menu, 6);

            CCSize cs = {80.f * s, 26.f * s};
            auto spr = CCNode::create();
            spr->setContentSize(cs);
            spr->addChild(th::panel(cs, th::pal().panel, th::accent()), 0);
            auto label = lab("Clear", true, 11.f, s, th::pal().text);
            label->setPosition({cs.width / 2.f, cs.height / 2.f});
            spr->addChild(label, 1);
            auto clear = CCMenuItemSpriteExtra::create(spr, this, menu_selector(PlayersPage::onClear));
            clear->setPosition({X(kDesignW - kPad - 40.f), Y(y + 13.f)});
            menu->addChild(clear);
        }
        y += kRecentHeadH;

        if (entries.empty()) {
            this->addMessage(y, kEmptyH, "Players you find or open here will show up in this list");
        } else {
            for (size_t i = 0; i < entries.size(); i++) {
                RecentRow r;
                r.entry = entries[i];

                ui::PlayerRowSpec spec;
                spec.s = s;
                spec.width = kContentW;
                spec.height = kRowH;
                spec.iconX = 20.f;
                spec.name = r.entry.name;
                spec.tag = static_cast<int>(i);
                spec.target = this;
                spec.onGD = menu_selector(PlayersPage::onGD);
                spec.onAtlas = menu_selector(PlayersPage::onAtlas);
                r.parts = ui::buildPlayerRow(spec);
                r.parts.row->setPosition({X(kPad), Y(y + kRowH)});
                m_body->addChild(r.parts.row, 3);

                ui::enableGDButton(r.parts); // the account id is all GD's popup needs
                m_rows.push_back(std::move(r));
                if (auto cached = gdusers::cached(m_rows[i].entry.name)) this->applyRecent(i, *cached);
                y += kRowStride;
            }
        }

        if (toTop) {
            m_scroll->scrollToTop();
        } else {
            float minY = std::min(0.f, m_size.height - m_contentH);
            layer->setPositionY(std::clamp(keepY, minY, 0.f));
        }

        this->resolveRecent();
    }

    float PlayersPage::addMessage(float top, float h, std::string const& message) {
        float s = m_s;
        float w = kContentW * s;
        auto box = th::panel({w, h * s});
        box->setPosition({X(kPad), Y(top + h)});
        m_body->addChild(box, 3);
        auto msg = lab(message, true, 14.f, s, th::pal().textMuted);
        th::fitWidth(msg, w - 40.f * s);
        put(box, msg, w / 2.f, h * s / 2.f, 0.5f, 2);
        return h;
    }

    float PlayersPage::addResult(float top) {
        float s = m_s;
        switch (m_state) {
            case Search::EmptyQuery: return this->addMessage(top, kMessageH, "Type a player name first");
            case Search::Searching: return this->addMessage(top, kMessageH, "Searching...");
            case Search::NotFound: return this->addMessage(top, kMessageH, "No GD player with that name");
            case Search::Failed:
                return this->addMessage(top, kMessageH, "Couldn't reach GD's servers - check your connection and try again");
            default: break;
        }

        std::string name = text::sanitize(m_result.username, false);
        if (int rank = pointercrate::top100Rank(m_result.username, m_result.accountID); rank > 0) name = fmt::format("#{} {}", rank, name);

        ui::PlayerRowSpec spec;
        spec.s = s;
        spec.width = kContentW;
        spec.height = kResultH;
        spec.iconX = 20.f;
        spec.iconBox = 80.f;
        spec.nameTop = 28.f;
        spec.subTop = 58.f;
        spec.namePx = 24.f;
        spec.highlight = true;
        spec.name = name;
        spec.tag = -1;
        spec.target = this;
        spec.onGD = menu_selector(PlayersPage::onGD);
        spec.onAtlas = menu_selector(PlayersPage::onAtlas);
        auto parts = ui::buildPlayerRow(spec);
        parts.row->setPosition({X(kPad), Y(top + kResultH)});
        m_body->addChild(parts.row, 3);
        ui::setPlayerLine(parts, statsLine(m_result));
        ui::showPlayer(parts, m_result);

        m_atlasLabel = lab(" ", false, 12.f, s, th::pal().textHint);
        put(parts.row, m_atlasLabel, (20.f + 80.f + 16.f) * s, (kResultH - 86.f) * s, 0.f, 3);
        m_atlasScale = m_atlasLabel->getScale();
        m_atlasMaxW = parts.textMaxW;
        this->updateAtlasLine();
        return kResultH;
    }

    void PlayersPage::updateAtlasLine() {
        if (!m_atlasLabel) return;
        m_atlasLabel->setString(m_atlasLine.empty() ? " " : m_atlasLine.c_str());
        m_atlasLabel->setScale(m_atlasScale);
        th::fitWidth(m_atlasLabel, m_atlasMaxW);
    }

    // ---- search -----------------------------------------------------------------------------
    void PlayersPage::search() {
        if (m_state == Search::Searching) return; // double presses are ignored
        auto name = trimmed(m_input->getString());
        m_atlasLabel = nullptr;
        m_atlasLine.clear();
        if (name.empty()) {
            m_state = Search::EmptyQuery;
            this->rebuildLater(true);
            return;
        }
        m_state = Search::Searching;
        this->rebuildLater(true); // runs after a cached answer too, and shows whatever the state is by then
        WeakRef<PlayersPage> weak = this;
        gdusers::lookup(name, [weak](gdusers::Result result) {
            if (auto self = weak.lock()) self->onSearchDone(result);
        }, true);
    }

    void PlayersPage::onSearchDone(gdusers::Result const& result) {
        if (result.status == gdusers::Status::Failed) {
            m_state = Search::Failed;
        } else if (result.status == gdusers::Status::NotFound) {
            m_state = Search::NotFound;
        } else {
            m_state = Search::Found;
            m_result = result.player;
            m_failStreak = 0;
            recent::add(m_result.username, m_result.accountID);
            m_atlasLine = "Checking the Atlas server...";

            // One plain profile lookup: no explicitView, so no session is ever created here.
            int id = m_result.accountID;
            WeakRef<PlayersPage> weak = this;
            server::fetchProfile(id, [weak, id](server::ProfileResult answer) {
                auto self = weak.lock();
                if (!self || self->m_state != Search::Found || self->m_result.accountID != id) return;
                if (answer.status == server::Lookup::Unreachable) {
                    if (auto stale = server::cachedProfile(id)) answer = *stale;
                }
                self->m_atlasLine = atlasText(answer);
                self->updateAtlasLine();
            });
        }
        this->rebuildLater(true);
    }

    // ---- recent rows --------------------------------------------------------------------------
    void PlayersPage::applyRecent(size_t index, gdusers::Result const& result) {
        if (index >= m_rows.size() || result.status == gdusers::Status::Failed) return;
        auto& r = m_rows[index];
        r.resolved = true;
        // The name may belong to somebody else by now: only the saved account is shown.
        r.found = result.status == gdusers::Status::Found && result.player.accountID == r.entry.accountID;
        if (!r.found) {
            ui::setPlayerLine(r.parts, "GD account not found under this name");
            return;
        }
        r.player = result.player;
        ui::setPlayerLine(r.parts, statsLine(r.player));
        ui::showPlayer(r.parts, r.player);
    }

    // One lookup at a time (the queue in GDUsers adds the 250 ms gap and puts searches first).
    void PlayersPage::resolveRecent() {
        if (m_inFlight || m_failStreak >= 3) return;
        for (auto const& row : m_rows) {
            if (row.resolved) continue;
            std::string name = row.entry.name;
            if (!m_tried.insert(gdusers::cacheKey(name)).second) continue;
            m_inFlight = true;
            WeakRef<PlayersPage> weak = this;
            gdusers::lookup(name, [weak, name](gdusers::Result result) {
                auto self = weak.lock();
                if (!self) return;
                self->m_inFlight = false;
                if (result.status == gdusers::Status::Failed) self->m_failStreak++;
                else self->m_failStreak = 0;
                auto key = gdusers::cacheKey(name); // rows may have been rebuilt meanwhile: match by name
                for (size_t i = 0; i < self->m_rows.size(); i++) {
                    if (gdusers::cacheKey(self->m_rows[i].entry.name) == key) self->applyRecent(i, result);
                }
                self->resolveRecent();
            });
            return;
        }
    }

    // ---- callbacks ----------------------------------------------------------------------------
    void PlayersPage::onSearch(CCObject*) {
        this->search();
    }

    void PlayersPage::onClear(CCObject*) {
        recent::clear();
        this->rebuildLater(false);
    }

    void PlayersPage::onGD(CCObject* sender) {
        int tag = static_cast<CCNode*>(sender)->getTag();
        recent::Entry entry;
        if (tag < 0) {
            if (m_state != Search::Found) return;
            entry = {m_result.username, m_result.accountID};
        } else {
            if (tag >= static_cast<int>(m_rows.size())) return;
            entry = m_rows[tag].entry;
        }
        recent::add(entry.name, entry.accountID); // opened: newest first
        ui::openGDProfile(entry.accountID);
        this->rebuildLater(false);
    }

    void PlayersPage::onAtlas(CCObject* sender) {
        int tag = static_cast<CCNode*>(sender)->getTag();
        profile::ViewedPlayer player;
        if (tag < 0) {
            if (m_state != Search::Found) return;
            player = m_result;
        } else {
            if (tag >= static_cast<int>(m_rows.size()) || !m_rows[tag].found) return;
            player = m_rows[tag].player;
        }
        recent::add(player.username, player.accountID);
        // Viewer scene pushed on top of this one; Back returns here.
        AtlasLayer::push(player);
        this->rebuildLater(false);
    }
}
