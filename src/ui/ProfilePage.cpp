#include "ProfilePage.hpp"
#include "EditAboutPopup.hpp"
#include "RankBackdrop.hpp"
#include "SkillWeb.hpp"
#include "../data/GDDL.hpp"
#include "ScrollKit.hpp"
#include "Theme.hpp"
#include "../data/Settings.hpp"
#include "../data/Text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas {
    // ---- constants (1280x720 design units) ------------------------------------
    static constexpr float kColW = 760.f;
    static constexpr float kMargin = 32.f;
    static constexpr float kHeadY = 84.f;        // header reference line: icon box spans kHeadY-52 .. kHeadY+52 (32 from the top)
    static constexpr float kIconBox = 104.f;
    static constexpr float kRowTop = 252.f;      // top of skillchart panel / first card
    static constexpr float kCardH = 100.f;
    static constexpr float kCardGap = 12.f;
    static constexpr float kLeftW = 300.f;
    static constexpr float kRowGap = 24.f;
    static constexpr float kAboutTop = 616.f;
    static constexpr float kAboutH = 190.f;
    static constexpr float kContentH = kAboutTop + kAboutH + 32.f;
    static constexpr float kViewerContentH = 252.f; // viewer mode ends below the chips row (y 198 + chip radius)
    static constexpr float kLimitedContentH = 330.f; // limited (private / closed) profile: chips + one message line
    static constexpr float kChipsY = 198.f;

    // ---- helpers ----------------------------------------------------------------
    static std::string withCommas(int value) {
        std::string s = std::to_string(value < 0 ? -value : value);
        for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(i, ",");
        return value < 0 ? "-" + s : s;
    }

    // Highlighted pill (accent outline) or a plain dark pill; light text in both.
    static CCNode* makePill(std::string const& text, float designH, float unit, bool light, float padding, float& outW) {
        auto lbl = th::labelPx(text, th::fontBold(), designH * 0.62f, unit, th::pal().heading);
        float w = lbl->getContentSize().width * lbl->getScale() + padding * 2.f * unit;
        float h = designH * unit;
        auto node = CCNode::create();
        node->setContentSize({w, h});
        node->setAnchorPoint({0.5f, 0.5f});
        node->addChild(light ? th::accentOutline({w, h}) : static_cast<CCNode*>(th::rounded({w, h}, th::pal().pillSoft)), 0);
        lbl->setPosition({w / 2.f, h / 2.f});
        node->addChild(lbl, 1);
        outW = w;
        return node;
    }

    // ---- lifecycle ----------------------------------------------------------------
    ProfilePage* ProfilePage::create(CCSize size, float unit, std::function<void()> openAdvisor,
                                     std::optional<profile::ViewedPlayer> viewed) {
        auto ret = new ProfilePage();
        ret->m_openAdvisor = std::move(openAdvisor);
        ret->m_viewed = std::move(viewed);
        if (ret->init(size, unit)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool ProfilePage::init(CCSize size, float unit) {
        if (!CCNode::init()) return false;
        m_size = size;
        m_u = unit;
        m_colW = kColW * unit;
        m_contentH = this->contentHeight();
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        // Background holder: covers the WHOLE screen (this page starts right of the sidebar, so it reaches left by the
        // sidebar width). Page colour (non-reactive only) + the rank backdrop, rebuilt only when the bracket changes.
        float fullW = std::max(size.width, CCDirector::sharedDirector()->getWinSize().width);
        m_background = CCNode::create();
        m_background->setAnchorPoint({0.f, 0.f});
        m_background->setContentSize({fullW, size.height});
        m_background->setPosition({size.width - fullW, 0.f});
        this->addChild(m_background, 0);

        // Center column: #0E0F12 with 1px borders.
        float colX = (size.width - m_colW) / 2.f;
        auto column = th::surfaceRect({m_colW, size.height}, th::pal().column);
        column->setPosition({colX, 0.f});
        this->addChild(column, 1);
        float line = std::max(1.f, unit);
        auto left = th::rect({line, size.height}, th::pal().border);
        left->setPosition({colX - line, 0.f});
        this->addChild(left, 1);
        auto right = th::rect({line, size.height}, th::pal().border);
        right->setPosition({colX + m_colW, 0.f});
        this->addChild(right, 1);

        // Scrollable content
        // Scroll view + scrollbar, anchored bottom-left so it lines up with the column.
        m_scroll = ui::makeScroll(this, CCSize{m_colW, size.height}, {colX, 0.f}, 2, 3.f);

        this->startServerLookup(); // viewer mode: cached server profile applies to the very first build
        this->rebuild(true);

        WeakRef<ProfilePage> weak = this;
        if (m_viewed) {
            // Another player: the only network source is the cached top-100 ranking (name match).
            if (pointercrate::top100NeedsRefresh()) {
                pointercrate::fetchTop100([weak](bool ok) {
                    if (!ok) return;
                    if (auto self = weak.lock()) self->rebuild(false);
                });
            }
            return true;
        }

        // Own profile: publish to the Atlas server when something changed since the last publish (no-op without the
        // player's consent / a GD login; throttled to the server's 10 s limit).
        server::autoPublish();

        // Background network refresh. The callback only holds a WeakRef, so a closed
        // page is never touched.
        profile::refresh([weak] {
            if (auto self = weak.lock()) self->rebuild(false);
        });

        // Same background scan the Advisor uses (does nothing when there is nothing new to look up). It keeps one
        // listener, so this replaces the Advisor's; the Advisor sets its own again when it is opened.
        skills::scan([weak] {
            if (auto self = weak.lock()) self->refreshSkillchart();
        });
        // scan() may have started a scan after the first build: the panel shows "Reading your demons..." then.
        this->refreshSkillchart();
        return true;
    }

    void ProfilePage::updateBackground() {
        // Rank for the backdrop. Viewed player: the current top-100 match. Own profile: the current top-100 match when
        // there is one, otherwise the highest rank ever reached (pcHighest). Unranked / > 100 = pure black, nothing else.
        int rank = m_viewed ? m_snap.pcTop100 : (m_snap.pcTop100 > 0 ? m_snap.pcTop100 : m_snap.pcHighest);
        auto bracket = bracketForRank(rank);
        int key = static_cast<int>(bracket);
        if (key == m_backgroundKey) return;
        m_backgroundKey = key;

        m_background->removeAllChildrenWithCleanup(true);
        auto full = m_background->getContentSize();
        // Reactive Background: the black behind everything is the reactive black (AtlasLayer); otherwise the page colour.
        if (!th::reactive()) m_background->addChild(th::rect(full, th::pal().bg), 0);
        if (auto backdrop = RankBackdrop::create(full, m_u, bracket)) {
            backdrop->setPosition({0.f, 0.f});
            m_background->addChild(backdrop, 1);
        }
    }

    float ProfilePage::contentHeight() const {
        // Viewer mode without an Atlas profile ends after the chips; the content layer still fills the view so it is
        // never 0 high / shorter than it.
        if (m_viewed && this->viewingLimited()) return std::max(kLimitedContentH * m_u, m_size.height);
        if (m_viewed && m_srvState != SrvState::Found) return std::max(kViewerContentH * m_u, m_size.height);
        if (m_viewed) return std::max(kContentH * m_u, m_size.height);
        return kContentH * m_u;
    }

    // ---- Atlas server profile of the viewed player -----------------------------------------------------------------
    void ProfilePage::startServerLookup() {
        m_srvState = SrvState::None;
        if (!m_viewed || m_viewed->accountID <= 0) return;
        int id = m_viewed->accountID;

        bool fresh = false;
        auto cached = server::cachedProfile(id, &fresh);
        m_srvState = SrvState::Loading;
        if (cached) {
            if (cached->status == server::Lookup::Found) {
                m_srvState = SrvState::Found;
                m_srv = cached->profile;
            } else if (cached->status == server::Lookup::NotFound) {
                m_srvState = SrvState::NotFound;
            }
        }
        if (this->viewingAtlasProfile()) {
            WeakRef<ProfilePage> weak = this;
            server::resolveLevels(m_srv.hardest, [weak] {
                if (auto self = weak.lock()) self->rebuild(false);
            });
        }
        // A fresh copy needs no request, unless it is a limited private profile that a session could unlock.
        if (fresh && cached && !server::needsSessionUpgrade(*cached)) return;

        // Opened on purpose (not a batch load): a limited private answer may create a session and fetch again.
        WeakRef<ProfilePage> weak = this;
        server::fetchProfile(id, [weak](server::ProfileResult result) {
            if (auto self = weak.lock()) self->onServerResult(result);
        }, true);
    }

    void ProfilePage::onServerResult(server::ProfileResult const& result) {
        switch (result.status) {
            case server::Lookup::Found: {
                m_srvState = SrvState::Found;
                m_srv = result.profile;
                if (!m_srv.limited) {
                    WeakRef<ProfilePage> weak = this;
                    server::resolveLevels(m_srv.hardest, [weak] {
                        if (auto self = weak.lock()) self->rebuild(false);
                    });
                }
                break;
            }
            case server::Lookup::NotFound:
                m_srvState = SrvState::NotFound;
                break;
            case server::Lookup::Unreachable:
                // Keep an older cached copy (Found / NotFound) on screen; only an unknown state becomes "unreachable".
                if (m_srvState == SrvState::Loading) m_srvState = SrvState::Unreachable;
                break;
        }
        this->rebuild(false);
    }

    void ProfilePage::rebuild(bool firstBuild) {
        m_snap = m_viewed ? profile::buildViewed(*m_viewed) : profile::build();
        if (this->viewingAtlasProfile()) {
            // The server's three level ids become the same cards the own profile shows (name / thumbnail / tier from the
            // Pointercrate list, the GDDL cache and remembered names; missing data is simply left out).
            for (size_t i = 0; i < 3 && i < m_srv.hardest.size(); i++) m_snap.top[i] = profile::cardForLevel(m_srv.hardest[i]);
            m_snap.completedDemons = static_cast<int>(m_srv.hardest.size());
        }
        m_contentH = this->contentHeight();
        this->updateBackground();

        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        bool resized = std::abs(layer->getContentSize().height - m_contentH) > 0.5f; // viewer: server profile arrived
        layer->removeAllChildrenWithCleanup(true);
        layer->setContentSize({m_colW, m_contentH});

        this->addHeader();
        this->addChips();
        if (this->viewingLimited()) this->addLimitedNote();
        if (!m_viewed || this->viewingAtlasProfile()) {
            this->addSkillchart();
            this->addTopThree();
            this->addAbout();
        }

        if (firstBuild || resized) m_scroll->scrollToTop();
        else layer->setPositionY(keepY); // keep the scroll position while data trickles in
    }

    // ---- header ----------------------------------------------------------------------
    void ProfilePage::addHeader() {
        auto layer = m_scroll->m_contentLayer;
        auto gm = GameManager::sharedState();

        // Icon in a dark rounded square at the top of the column.
        float box = kIconBox * m_u;
        auto iconBox = th::panel({box, box}, th::pal().panelInner, th::pal().border);
        iconBox->setPosition({X(kMargin), Y(kHeadY - 52.f + kIconBox)});
        layer->addChild(iconBox, 5);

        // Viewer mode: the viewed player's icon, colours and glow from the profile popup's score. Own profile: real cube,
        // colours and glow from local data (no network). The getters unwrap SeedValues.
        SimplePlayer* player = nullptr;
        if (m_viewed) {
            auto const& v = *m_viewed;
            player = SimplePlayer::create(1); // always a valid cube frame; the real icon is set below
            // GD 2.2 loads icon textures on demand; harmless if already loaded.
            gm->loadIcon(v.iconID, (int)v.iconType, player->m_iconRequestID);
            player->updatePlayerFrame(v.iconID, static_cast<IconType>(v.iconType));
            player->setColor(gm->colorForIdx(v.color1));
            player->setSecondColor(gm->colorForIdx(v.color2));
            if (v.glow) player->setGlowOutline(gm->colorForIdx(v.glowColor));
            else player->disableGlowOutline();
        } else {
            player = SimplePlayer::create(gm->getPlayerFrame());
            player->updatePlayerFrame(gm->getPlayerFrame(), IconType::Cube);
            player->setColor(gm->colorForIdx(gm->getPlayerColor()));
            player->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
            if (gm->getPlayerGlow()) player->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
            else player->disableGlowOutline();
        }
        // A cube icon is roughly 30 GD units tall at scale 1 (SimplePlayer's own content size is not reliable).
        player->setScale(box * 0.62f / 30.f);
        player->setPosition({box / 2.f, box / 2.f});
        iconBox->addChild(player, 5);

        // Username
        float nameX = X(kMargin + kIconBox + 20.f);
        std::string shownName = text::sanitize(m_snap.username, false);
        if (shownName.empty()) shownName = "Player";
        if (m_snap.pcTop100 > 0) shownName = fmt::format("#{} {}", m_snap.pcTop100, shownName); // top-100 match
        auto name = th::labelPx(shownName, th::fontBold(), 44.f, m_u);
        name->setAnchorPoint({0.f, 0.5f});
        name->setPosition({nameX, Y(kHeadY + 30.f)});
        th::fitWidth(name, X(300.f));
        layer->addChild(name, 5);

        std::string sub;
        if (m_viewed) {
            switch (m_srvState) {
                case SrvState::Found:
                    sub = m_srv.limited ? "Atlas profile" : "Atlas profile - updated " + server::relativeTime(m_srv.updatedAt);
                    break;
                case SrvState::Loading: sub = "Checking the Atlas server..."; break;
                case SrvState::Unreachable: sub = "Could not reach the Atlas server"; break;
                default: sub = "Player Has Not Installed Atlas Yet..."; break;
            }
        }
        else if (!m_snap.loggedIn) sub = "Not logged in to a GD account";
        else if (m_snap.pcRank > 0) sub = fmt::format("Pointercrate #{}", m_snap.pcRank);
        else if (m_snap.pcKnown) sub = "Not on the Pointercrate ranking";
        else sub = "Checking Pointercrate...";
        auto subLabel = th::labelPx(sub, th::fontText(), 20.f, m_u, th::pal().textMuted);
        subLabel->setAnchorPoint({0.f, 0.5f});
        subLabel->setPosition({nameX, Y(kHeadY + 62.f)});
        th::fitWidth(subLabel, X(340.f));
        layer->addChild(subLabel, 5);

        // A full profile that is private: only friends (and the owner) get to see it.
        if (this->viewingAtlasProfile() && m_srv.visibility == "private") {
            auto note = th::labelPx("Private profile - visible to friends", th::fontText(), 16.f, m_u, th::pal().textMuted);
            note->setAnchorPoint({0.f, 0.5f});
            note->setPosition({nameX, Y(kHeadY + 86.f)});
            th::fitWidth(note, X(340.f));
            layer->addChild(note, 5);
        }

        // Best leaderboard rank, right-aligned.
        // Only the STARS rank can be obtained from RobTop's servers (getGJUserInfo20 key 30).
        // Demons/Moons ranks are not exposed per player, so they are left out of the comparison.
        std::string rankText = "--";
        std::string category;
        if (!m_snap.loggedIn) {
            category = "Log in to GD to see ranks";
        } else if (m_snap.hasStats && m_snap.stats.globalRank > 0) {
            rankText = "#" + withCommas(m_snap.stats.globalRank);
            category = "STARS";
        } else if (m_snap.hasStats) {
            category = "STARS - unranked";
        } else {
            category = "Loading...";
        }

        float rightX = X(kColW - kMargin);
        auto cap = th::labelPx("BEST LEADERBOARD RANK", th::fontBold(), 14.f, m_u, th::pal().textMuted);
        cap->setAnchorPoint({1.f, 0.5f});
        cap->setPosition({rightX, Y(kHeadY + 16.f)});
        layer->addChild(cap, 5);

        auto big = th::labelPx(rankText, th::fontBold(), 54.f, m_u);
        big->setAnchorPoint({1.f, 0.5f});
        big->setPosition({rightX, Y(kHeadY + 52.f)});
        th::fitWidth(big, X(220.f));
        layer->addChild(big, 5);

        auto cat = th::labelPx(category, th::fontText(), 20.f, m_u, th::pal().text);
        cat->setAnchorPoint({1.f, 0.5f});
        cat->setPosition({rightX, Y(kHeadY + 86.f)});
        layer->addChild(cat, 5);
    }

    // Limited private / closed profile: the nametag and chips above, this line instead of the sections.
    void ProfilePage::addLimitedNote() {
        auto layer = m_scroll->m_contentLayer;
        std::string text = m_srv.visibility == "closed" ? "This profile is closed" : "This profile is private";
        auto label = th::labelPx(text, th::fontText(), 22.f, m_u, th::pal().textMuted);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({X(kMargin), Y(kChipsY + 56.f)});
        th::fitWidth(label, X(kColW - 2.f * kMargin));
        layer->addChild(label, 5);
    }

    CCNode* ProfilePage::makeChip(std::string const& text, bool highlighted, float& outWidth) {
        return makePill(text, 28.f, m_u, highlighted, 12.f, outWidth);
    }

    void ProfilePage::addChips() {
        auto layer = m_scroll->m_contentLayer;
        float x = X(kMargin);
        float cy = Y(kChipsY);
        std::vector<std::pair<CCNode*, float>> chips; // chip, width
        auto place = [&](std::string const& text, bool highlight) {
            float w = 0.f;
            auto chip = this->makeChip(text, highlight, w);
            chips.emplace_back(chip, w);
            layer->addChild(chip, 5);
        };

        // The best category (the only one with a rank) is highlighted.
        bool hasRank = m_snap.hasStats && m_snap.stats.globalRank > 0;
        place(hasRank ? "STARS  #" + withCommas(m_snap.stats.globalRank) : "STARS  --", hasRank);
        if (m_snap.hasStats) {
            // Counts only: RobTop's servers give no per-player rank for these.
            place("DEMONS  " + withCommas(m_snap.stats.demons), false);
            place("MOONS  " + withCommas(m_snap.stats.moons), false);
        }
        if (m_snap.pcRank > 0) place("POINTERCRATE  #" + std::to_string(m_snap.pcRank), false);

        // one row: shrunk together when large numbers would make it wider than the column
        float total = 0.f;
        for (auto const& [chip, w] : chips) total += w;
        float gap = 8.f * m_u;
        float room = X(kColW - 2.f * kMargin) - gap * static_cast<float>(chips.empty() ? 0 : chips.size() - 1);
        float shrink = total > room ? room / total : 1.f;
        for (auto const& [chip, w] : chips) {
            chip->setScale(shrink);
            chip->setPosition({x + w * shrink / 2.f, cy});
            x += w * shrink + gap;
        }
    }

    // ---- skillchart -------------------------------------------------------------------
    void ProfilePage::refreshSkillchart() {
        // Only this section is rebuilt while the scan trickles in (not the whole page, which would reload thumbnails).
        auto layer = m_scroll->m_contentLayer;
        float keepY = layer->getPositionY();
        if (auto old = layer->getChildByID("skillchart"_spr)) old->removeFromParentAndCleanup(true);
        this->addSkillchart();
        layer->setPositionY(keepY);
    }

    void ProfilePage::startSkillFill() {
        auto tiers = gddl::cachedTiers();
        auto const& tags = gddl::cachedTags();
        m_fillQueue.clear();
        for (size_t i = 0; i < m_srv.hardest.size() && i < 3; i++) {
            int id = m_srv.hardest[i];
            if (id <= 0) continue;
            auto it = tiers.find(id);
            if (it == tiers.end() || (it->second > 0 && !tags.contains(id))) m_fillQueue.push_back(id);
        }
        if (m_fillQueue.empty()) { // everything is cached
            m_fillState = FillState::Done;
            return;
        }
        m_fillState = FillState::Loading;
        this->fillStep();
    }

    // Sends the next request for the first queued level. Callbacks always arrive later (never from inside this call).
    // A failed level is dropped.
    void ProfilePage::fillStep() {
        while (!m_fillQueue.empty()) {
            int id = m_fillQueue.front();
            auto tiers = gddl::cachedTiers();
            auto it = tiers.find(id);
            bool needTier = it == tiers.end();
            if (!needTier && (it->second <= 0 || gddl::cachedTags().contains(id))) {
                m_fillQueue.erase(m_fillQueue.begin());
                continue;
            }
            WeakRef<ProfilePage> weak = this;
            auto next = [weak](bool ok) {
                auto self = weak.lock();
                if (!self || self->m_fillQueue.empty()) return;
                if (!ok) self->m_fillQueue.erase(self->m_fillQueue.begin());
                self->fillStep();
            };
            if (needTier) gddl::fetchTier(id, next);
            else gddl::fetchTags(id, next);
            return;
        }
        m_fillState = FillState::Done;
        if (this->viewingAtlasProfile()) this->refreshSkillchart();
    }

    void ProfilePage::addSkillchart() {
        auto layer = m_scroll->m_contentLayer;
        auto section = CCNode::create();
        section->setID("skillchart"_spr);
        // ScrollLayer hides children whose box is outside the view; a 0x0 node at the bottom of the content
        // layer would be hidden (with everything in it), so the section covers the whole content layer.
        section->setAnchorPoint({0.f, 0.f});
        section->setPosition({0.f, 0.f});
        section->setContentSize(layer->getContentSize());
        layer->addChild(section, 3);

        auto heading = th::labelPx("SKILLCHART", th::fontBold(), 18.f, m_u, th::pal().textMuted);
        heading->setAnchorPoint({0.f, 0.5f});
        heading->setPosition({X(kMargin), Y(kRowTop - 20.f)});
        section->addChild(heading, 2);

        float panelH = 3 * kCardH + 2 * kCardGap;
        auto panel = th::panel({kLeftW * m_u, panelH * m_u});
        panel->setPosition({X(kMargin), Y(kRowTop + panelH)});
        section->addChild(panel, 1);

        float pw = kLeftW * m_u, ph = panelH * m_u;
        auto L = [&](float topOffset) { return (panelH - topOffset) * m_u; };
        float radius = 62.f * m_u;

        if (this->viewingAtlasProfile()) {
            // Another player's skills from the Atlas server: 8 ints 0..100 (order of skills::kAxes), no tiers.
            skills::rule::Scores scores{};
            bool any = false;
            for (int i = 0; i < SkillWeb::kAxes; i++) {
                scores[i].hardest = std::clamp(m_srv.skills[i], 0, 100);
                any = any || scores[i].hardest > 0;
            }
            bool filled = false; // built here from their hardest levels
            if (!any && !m_srv.hardest.empty()) {
                if (m_fillState == FillState::Idle) this->startSkillFill();
                if (m_fillState == FillState::Done) {
                    auto known = gddl::cachedTiers();
                    auto const& tags = gddl::cachedTags();
                    auto const axes = skills::axisTags();
                    for (size_t i = 0; i < m_srv.hardest.size() && i < 3; i++) {
                        int id = m_srv.hardest[i];
                        auto tier = known.find(id);
                        auto list = tags.find(id);
                        if (tier != known.end() && list != tags.end()) {
                            skills::rule::addLevel(scores, axes, tier->second, list->second);
                        }
                    }
                    for (auto const& score : scores) any = any || score.hardest > 0;
                    filled = any;
                }
            }

            std::array<float, SkillWeb::kAxes> values = {};
            std::array<int, SkillWeb::kAxes> tiers = {};
            for (int i = 0; i < SkillWeb::kAxes; i++) values[i] = static_cast<float>(scores[i].hardest);
            uint8_t strong = 0, weak = 0;
            if (any) {
                auto order = skills::rule::strongestFirst(scores);
                for (int k = 0; k < 3; k++) {
                    int high = order[k], low = order[SkillWeb::kAxes - 1 - k];
                    if (scores[high].hardest > 0) strong |= static_cast<uint8_t>(1u << high);
                    // a web from three levels says nothing about the skills they do not have
                    if (!filled || scores[low].hardest > 0) weak |= static_cast<uint8_t>(1u << low);
                }
            }
            auto skillWeb = SkillWeb::create(radius, values, tiers, strong, weak, true, m_u, any, false, 10.f, 66.f * m_u);
            skillWeb->setPosition({pw / 2.f, L(138.f)});
            panel->addChild(skillWeb, 2);
            if (!any) {
                auto note = th::labelPx(m_fillState == FillState::Loading ? "Reading their hardest..." : "No skill data yet",
                                        th::fontText(), 15.f, m_u, th::pal().text);
                th::fitWidth(note, pw - 24.f * m_u);
                note->setPosition({pw / 2.f, L(252.f)});
                panel->addChild(note, 3);
            }
            return; // no Advisor button for another player
        }

        auto web = skills::compute();

        // Real web (same data as the Advisor), compact: short labels without the tier. Empty rings while locked.
        auto skillWeb = SkillWeb::createFromWeb(web, radius, true, m_u, false, 10.f, 66.f * m_u);
        skillWeb->setPosition({pw / 2.f, L(138.f)});
        panel->addChild(skillWeb, 2);

        bool hasData = false;
        for (auto const& axis : web.axes) hasData = hasData || axis.value > 0.f;
        if (!web.unlocked || !hasData) {
            std::string msg = skills::scanning() ? "Reading your demons..."
                : web.readFailed ? skills::kReadFailedText
                : web.unlocked ? "No skill tags on your demons yet" : skills::kLockedText;
            auto note = th::labelPx(msg, th::fontText(), 15.f, m_u, th::pal().text);
            th::fitWidth(note, pw - 24.f * m_u);
            note->setPosition({pw / 2.f, L(252.f)});
            panel->addChild(note, 3);
        }

        // "Open Advisor for details": blue gradient button, switches to the Advisor tab.
        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({pw, ph});
        auto btn = th::gradientButton({206.f * m_u, 28.f * m_u}, "Open Advisor for details", this,
                                      menu_selector(ProfilePage::onOpenAdvisor));
        btn->setPosition({pw / 2.f, L(290.f)});
        menu->addChild(btn);
        panel->addChild(menu, 6);
    }

    void ProfilePage::onOpenAdvisor(CCObject*) {
        // The callback replaces this page (it is removed from the scene), so run it after this button handler returns.
        if (!m_openAdvisor) return;
        auto cb = m_openAdvisor;
        geode::queueInMainThread([cb] { cb(); });
    }

    // ---- top 3 hardest ------------------------------------------------------------------
    CCNode* ProfilePage::makeThumbPlaceholder(CCSize size) {
        // Dark box with diagonal stripes (also shown when a thumbnail fails to load).
        auto node = CCNode::create();
        node->setContentSize(size);
        node->setAnchorPoint({0.f, 0.f});
        node->addChild(th::rect(size, th::pal().inset), 0);

        auto draw = CCDrawNode::create();
        float w = size.width, h = size.height;
        float step = 12.f * m_u;
        for (float k = -h; k < w; k += step) {
            // Line from (k, 0) to (k + h, h), clipped to the box.
            float x0 = k, y0 = 0.f, x1 = k + h, y1 = h;
            if (x0 < 0.f) { y0 = -x0; x0 = 0.f; }
            if (x1 > w) { y1 = h - (x1 - w); x1 = w; }
            if (x0 >= w || y1 <= 0.f || y0 >= h) continue;
            draw->drawSegment({x0, y0}, {x1, y1}, std::max(0.5f, 0.5f * m_u), th::c4f(th::pal().stripe));
        }
        node->addChild(draw, 1);
        return node;
    }

    void ProfilePage::addCard(int index, profile::TopCard const& card) {
        auto layer = m_scroll->m_contentLayer;
        float cardTop = kRowTop + index * (kCardH + kCardGap);
        float cw = (kColW - 2 * kMargin - kLeftW - kRowGap) * m_u;
        float ch = kCardH * m_u;

        auto panel = th::panel({cw, ch});
        panel->setPosition({X(kMargin + kLeftW + kRowGap), Y(cardTop + kCardH)});
        layer->addChild(panel, 3);

        // 16:9 thumbnail on the left (~150 design units wide)
        float tw = 150.f * m_u, thh = tw * 9.f / 16.f;
        float tx = 8.f * m_u, ty = (ch - thh) / 2.f;
        auto placeholder = this->makeThumbPlaceholder({tw, thh});
        placeholder->setPosition({tx, ty});
        panel->addChild(placeholder, 2);

        if (card.filled && !card.thumbUrl.empty() && settings::thumbnails()) { // off: stripes only
            // LazySprite loads in the background; on failure it stays empty and the stripes show.
            auto thumb = LazySprite::create({tw, thh}, false);
            thumb->setAutoResize(true);
            thumb->setPosition({tx + tw / 2.f, ty + thh / 2.f});
            thumb->loadFromUrl(card.thumbUrl);
            panel->addChild(thumb, 3);
        }

        float textX = tx + tw + 14.f * m_u;
        float textW = cw - textX - 10.f * m_u;

        // "#N hardest" chip
        float chipW = 0.f;
        auto chip = makePill(fmt::format("#{} HARDEST", index + 1), 22.f, m_u, false, 9.f, chipW);
        chip->setAnchorPoint({0.f, 0.5f});
        chip->setPosition({textX, ch - 20.f * m_u});
        panel->addChild(chip, 4);

        // Name
        std::string name = card.filled ? card.name : (m_snap.completedDemons == 0 ? "No completions yet" : "-");
        if (name.empty()) name = "Level " + std::to_string(card.levelID);
        auto nameLabel = th::labelPx(name, th::fontBold(), 26.f, m_u, card.filled ? th::pal().heading : th::pal().textMuted);
        nameLabel->setAnchorPoint({0.f, 0.5f});
        nameLabel->setPosition({textX, ch / 2.f - 2.f * m_u});
        th::fitWidth(nameLabel, textW);
        panel->addChild(nameLabel, 4);

        // Meta line: GDDL tier and/or Pointercrate position (falls back to in-game difficulty)
        std::string meta = "-";
        if (card.filled) {
            std::vector<std::string> parts;
            if (card.pcPosition > 0) parts.push_back("Pointercrate #" + std::to_string(card.pcPosition));
            if (card.gddlTier > 0) parts.push_back("GDDL Tier " + std::to_string(card.gddlTier));
            if (parts.empty()) parts.push_back(card.difficulty >= 6 ? profile::difficultyName(card.difficulty) : "No rating info");
            meta.clear();
            for (size_t i = 0; i < parts.size(); i++) meta += (i ? "  |  " : "") + parts[i];
        }
        auto metaLabel = th::labelPx(meta, th::fontText(), 19.f, m_u, th::pal().textMuted);
        metaLabel->setAnchorPoint({0.f, 0.5f});
        metaLabel->setPosition({textX, 22.f * m_u});
        th::fitWidth(metaLabel, textW);
        panel->addChild(metaLabel, 4);
    }

    void ProfilePage::addTopThree() {
        auto layer = m_scroll->m_contentLayer;
        auto heading = th::labelPx("TOP 3 HARDEST", th::fontBold(), 18.f, m_u, th::pal().textMuted);
        heading->setAnchorPoint({0.f, 0.5f});
        heading->setPosition({X(kMargin + kLeftW + kRowGap), Y(kRowTop - 20.f)});
        layer->addChild(heading, 5);

        for (int i = 0; i < 3; i++) this->addCard(i, m_snap.top[i]);
    }

    // ---- about me -----------------------------------------------------------------------
    void ProfilePage::addAbout() {
        auto layer = m_scroll->m_contentLayer;
        float pw = (kColW - 2 * kMargin) * m_u, ph = kAboutH * m_u;
        auto panel = th::panel({pw, ph});
        panel->setPosition({X(kMargin), Y(kAboutTop + kAboutH)});
        layer->addChild(panel, 3);

        auto title = th::labelPx("ABOUT ME", th::fontBold(), 18.f, m_u, th::pal().textMuted);
        title->setAnchorPoint({0.f, 0.5f});
        title->setPosition({18.f * m_u, ph - 26.f * m_u});
        panel->addChild(title, 4);

        bool theirs = this->viewingAtlasProfile(); // another player's About Me from the server: read only
        // Printable ASCII + newline only (server text and old saved text alike) before it reaches a label.
        std::string text = text::sanitize(theirs ? m_srv.about : Mod::get()->getSavedValue<std::string>("about-me", ""));
        bool empty = text.empty();
        float bodyScale = 22.f * m_u * th::capFactor(th::fontText()) / th::lineHeight(th::fontText());
        float wrapWidth = (pw - 36.f * m_u) / bodyScale; // width is in unscaled font units
        auto body = CCLabelBMFont::create(
            empty ? (theirs ? "Nothing written yet." : "Tap Edit to write something about yourself.") : text.c_str(),
            th::fontText(), wrapWidth, kCCTextAlignmentLeft
        );
        body->setScale(bodyScale);
        body->setAnchorPoint({0.f, 1.f});
        body->setPosition({18.f * m_u, ph - 52.f * m_u});
        body->setColor(empty ? th::pal().textMuted : th::pal().text);
        panel->addChild(body, 4);

        if (theirs) return; // no Edit button

        // Edit button (light pill)
        float ew = 0.f;
        auto pill = makePill("EDIT", 26.f, m_u, true, 14.f, ew);
        auto menu = ui::ScrollMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setContentSize({pw, ph});
        auto btn = CCMenuItemSpriteExtra::create(pill, this, menu_selector(ProfilePage::onEditAbout));
        btn->setPosition({pw - 18.f * m_u - ew / 2.f, ph - 26.f * m_u});
        menu->addChild(btn);
        panel->addChild(menu, 6);
    }

    void ProfilePage::onEditAbout(CCObject*) {
        WeakRef<ProfilePage> weak = this;
        auto current = Mod::get()->getSavedValue<std::string>("about-me", "");
        EditAboutPopup::create(current, [weak](std::string const& text) {
            Mod::get()->setSavedValue<std::string>("about-me", text);
            server::autoPublish(); // publishes now, or a few seconds later when the server's 10 s limit is still running
            if (auto self = weak.lock()) self->rebuild(false);
        })->show();
    }
}
