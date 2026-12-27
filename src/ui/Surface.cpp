#include "Surface.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::ui {
    namespace {
        constexpr int kArc = 4;                      // segments per rounded corner
        constexpr int kMaxPoints = 4 * (kArc + 1);
        constexpr float kRingAlpha = 0.8f;

        // Main thread only. Each Surface adds / removes itself, so no weak references are needed.
        std::unordered_set<Surface*>& live() {
            static std::unordered_set<Surface*> s;
            return s;
        }

        ccColor4F premul(ccColor3B c, float a) {
            return ccc4f(c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a);
        }
    }

    Surface* Surface::create(CCSize size, ccColor3B fill, ccColor3B border, float alpha, float radius, bool ring) {
        auto ret = new Surface();
        if (ret->init(size, fill, border, alpha, radius, ring)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    Surface::~Surface() {
        live().erase(this);
    }

    void Surface::setAlphaAll(float alpha) {
        for (auto s : live()) s->setFillAlpha(alpha);
    }

    // Counter-clockwise outline starting at the bottom-left corner arc; returns the point count (<= kMaxPoints).
    int Surface::outline(CCPoint* out) const {
        float w = m_size.width, h = m_size.height;
        float r = std::min(m_radius, std::min(w, h) * 0.5f);
        if (r <= 0.01f) {
            out[0] = CCPoint{0.f, 0.f};
            out[1] = CCPoint{w, 0.f};
            out[2] = CCPoint{w, h};
            out[3] = CCPoint{0.f, h};
            return 4;
        }
        // corner centres and start angles (degrees): BL 180, BR 270, TR 0, TL 90
        CCPoint centers[4] = {{r, r}, {w - r, r}, {w - r, h - r}, {r, h - r}};
        float start[4] = {180.f, 270.f, 0.f, 90.f};
        int n = 0;
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i <= kArc; i++) {
                float a = (start[c] + 90.f * static_cast<float>(i) / kArc) * 3.14159265f / 180.f;
                out[n++] = CCPoint{centers[c].x + r * std::cos(a), centers[c].y + r * std::sin(a)};
            }
        }
        return n;
    }

    bool Surface::init(CCSize size, ccColor3B fill, ccColor3B border, float alpha, float radius, bool ring) {
        if (!CCNode::init()) return false;
        m_size = size;
        m_color = fill;
        m_alpha = alpha;
        m_radius = radius;
        this->setContentSize(size);
        this->setAnchorPoint({0.f, 0.f});

        m_fill = CCDrawNode::create();
        this->addChild(m_fill, 0);
        this->redraw();

        if (ring) {
            auto line = CCDrawNode::create();
            CCPoint pts[kMaxPoints];
            int n = this->outline(pts);
            auto col = premul(border, kRingAlpha);
            for (int i = 0; i < n; i++) line->drawSegment(pts[i], pts[(i + 1) % n], 0.5f, col);
            this->addChild(line, 1);
        }
        live().insert(this);
        return true;
    }

    void Surface::redraw() {
        m_fill->clear();
        CCPoint pts[kMaxPoints];
        int n = this->outline(pts);
        // borderWidth 0 + transparent border = fill only (same call SkillWeb makes)
        m_fill->drawPolygon(pts, static_cast<unsigned int>(n), premul(m_color, m_alpha), 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
    }

    void Surface::setFillAlpha(float alpha) {
        alpha = std::clamp(alpha, 0.f, 1.f);
        if (std::fabs(alpha - m_alpha) < 1e-4f) return;
        m_alpha = alpha;
        this->redraw();
    }
}
