#include "AshField.hpp"
#include "Theme.hpp"

#include <cmath>
#include <cstdlib>

using namespace geode::prelude;

namespace atlas {
    static float rnd() {
        return static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
    }

    // hue 0..1 -> rgb 0..1
    static void hueToRgb(float h, float& r, float& g, float& b) {
        float x = h * 6.f;
        int i = static_cast<int>(std::floor(x)) % 6;
        float f = x - std::floor(x);
        float q = 1.f - f;
        switch (i) {
            case 0: r = 1; g = f; b = 0; break;
            case 1: r = q; g = 1; b = 0; break;
            case 2: r = 0; g = 1; b = f; break;
            case 3: r = 0; g = q; b = 1; break;
            case 4: r = f; g = 0; b = 1; break;
            default: r = 1; g = 0; b = q; break;
        }
    }

    AshField* AshField::create(CCSize size, float unit, ccColor3B tint, bool rainbow) {
        auto ret = new AshField();
        if (ret->init(size, unit, tint, rainbow)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    AshField* AshField::createTwoColor(CCSize size, float unit, ccColor3B a, ccColor3B b, float bChance) {
        auto ret = new AshField();
        ret->m_twoColor = true;
        ret->m_tint2 = b;
        ret->m_bChance = bChance;
        if (ret->init(size, unit, a, false)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool AshField::init(CCSize size, float unit, ccColor3B tint, bool rainbow) {
        if (!CCNode::init()) return false;
        m_size = size;
        m_unit = unit;
        m_tint = tint;
        m_rainbow = rainbow;
        this->setContentSize(size);

        m_draw = CCDrawNode::create();
        this->addChild(m_draw);

        m_dots.resize(48);
        for (auto& d : m_dots) this->respawn(d, true);

        // 30 updates per second is plenty for slow ash.
        this->schedule(schedule_selector(AshField::step), 1.f / 30.f);
        return true;
    }

    void AshField::respawn(Dot& d, bool anywhere) {
        d.x = rnd() * m_size.width;
        d.y = anywhere ? rnd() * m_size.height : -4.f * m_unit;
        d.speedY = (14.f + rnd() * 30.f) * m_unit;   // upward
        d.speedX = -(4.f + rnd() * 12.f) * m_unit;   // slightly left
        d.radius = (0.8f + rnd() * 1.8f) * m_unit;
        d.phase = rnd() * 6.28f;
        d.life = anywhere ? rnd() : 0.f;
        d.lifeRate = 0.06f + rnd() * 0.1f;
        d.hue = rnd();
        d.useB = m_twoColor && rnd() < m_bChance;
    }

    void AshField::step(float dt) {
        m_time += dt;
        m_draw->clear();
        for (auto& d : m_dots) {
            d.life += d.lifeRate * dt;
            d.y += d.speedY * dt;
            d.x += d.speedX * dt + std::sin(m_time * 1.3f + d.phase) * 6.f * m_unit * dt;
            if (d.life >= 1.f || d.y > m_size.height + 4.f * m_unit || d.x < -4.f * m_unit) {
                this->respawn(d, false);
                continue;
            }
            // fade in over the first 20%, out over the last 40%
            float a = d.life < 0.2f ? d.life / 0.2f : (d.life > 0.6f ? (1.f - d.life) / 0.4f : 1.f);
            a *= 0.55f;

            float r = m_tint.r / 255.f, g = m_tint.g / 255.f, b = m_tint.b / 255.f;
            if (m_rainbow) hueToRgb(std::fmod(d.hue + m_time * 0.05f, 1.f), r, g, b);
            else if (m_twoColor && d.useB) {
                r = m_tint2.r / 255.f; g = m_tint2.g / 255.f; b = m_tint2.b / 255.f;
            }
            // drawCircle (drawDot draws squares in GD) with a premultiplied colour (CCDrawNode blends ONE / ONE_MINUS_SRC_ALPHA)
            m_draw->drawCircle({d.x, d.y}, d.radius, atlas::theme::pm(r, g, b, a), 0.f, ccc4f(0.f, 0.f, 0.f, 0.f), 8);
        }
    }
}
