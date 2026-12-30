#include "ReactiveBackground.hpp"
#include "../audio/AtlasMusic.hpp"
#include "../data/Settings.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace atlas {
    namespace {
        constexpr int kTex = 256;

        // Alpha stops along the gradient line (t = 0 at the top-right corner, 1 at the opposite corner):
        // 100 % at 0, 55 % at 22 %, 18 % at 46 %, 0 at 72 % (mockup Reactive.dc.html, linear-gradient(225deg, ...)).
        float alphaAt(float t) {
            constexpr float ts[4] = {0.f, 0.22f, 0.46f, 0.72f};
            constexpr float as[4] = {1.f, 0.55f, 0.18f, 0.f};
            if (t <= ts[0]) return as[0];
            for (int i = 1; i < 4; i++) {
                if (t <= ts[i]) {
                    float k = (t - ts[i - 1]) / (ts[i] - ts[i - 1]);
                    return as[i - 1] + (as[i] - as[i - 1]) * k;
                }
            }
            return 0.f;
        }

        struct SharedPulse {
            MusicPulse pulse;
            int users = 0;
            unsigned frame = 0;
            bool sampled = false;
            float value = 0.f;
            bool active = false;
        };

        // Never destroyed: at game exit FMOD may already be gone when static destructors run.
        SharedPulse& shared() {
            static auto* s = new SharedPulse;
            return *s;
        }

        void sample(float dt) {
            auto& s = shared();
            unsigned frame = CCDirector::get()->getTotalFrames();
            if (s.sampled && frame == s.frame) return;
            s.sampled = true;
            s.frame = frame;
            s.value = s.pulse.update(dt);
            s.active = s.pulse.mode() != MusicPulse::Mode::None;
        }
    }

    float ReactiveBackground::levelForPulse(float pulse) {
        return std::clamp((pulse - kPulseLo) / (kPulseHi - kPulseLo), 0.f, 1.f);
    }

    // The gradient line of a CSS `linear-gradient(225deg, ...)` in a W x H box starts at the top-right corner and has
    // length (W + H) / sqrt(2); a point's position along it is (dx + dy) / (W + H) where dx / dy are its distances from
    // the right / top edge. The texture is stretched over the screen, so the formula uses the real screen aspect.
    // RGB is white, only alpha carries the stops; the sprite colour (grey level from the intensity setting) tints it.
    CCTexture2D* ReactiveBackground::makeGradientTexture(CCSize screen) {
        std::vector<unsigned char> px(static_cast<size_t>(kTex) * kTex * 4);
        float W = std::max(1.f, screen.width), H = std::max(1.f, screen.height);
        for (int y = 0; y < kTex; y++) {
            float v = (static_cast<float>(y) + 0.5f) / kTex; // 0 at the top (first row of the buffer is the top)
            for (int x = 0; x < kTex; x++) {
                float u = (static_cast<float>(x) + 0.5f) / kTex;
                float t = ((1.f - u) * W + v * H) / (W + H);
                auto* p = &px[(static_cast<size_t>(y) * kTex + x) * 4];
                p[0] = p[1] = p[2] = 255;
                p[3] = static_cast<unsigned char>(std::lround(std::clamp(alphaAt(t), 0.f, 1.f) * 255.f));
            }
        }
        auto tex = new CCTexture2D();
        if (!tex->initWithData(px.data(), kCCTexture2DPixelFormat_RGBA8888, kTex, kTex, CCSize(kTex, kTex))) {
            delete tex;
            return nullptr;
        }
        tex->autorelease();
        tex->setAntiAliasTexParameters(); // bilinear
        return tex;
    }

    ReactiveBackground* ReactiveBackground::create(CCSize size, bool gdMenu) {
        auto ret = new ReactiveBackground();
        ret->m_gdMenu = gdMenu;
        if (ret->init(size)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    ReactiveBackground::~ReactiveBackground() {
        this->drop();
    }

    void ReactiveBackground::hold() {
        if (m_holding) return;
        m_holding = true;
        shared().users++;
    }

    void ReactiveBackground::drop() {
        if (!m_holding) return;
        m_holding = false;
        auto& s = shared();
        if (--s.users > 0) return;
        s.pulse.shutdown(); // worker thread stopped, GD's metering put back as it was
        s.sampled = false;
    }

    void ReactiveBackground::onEnter() {
        CCNode::onEnter();
        this->hold();
    }

    bool ReactiveBackground::init(CCSize size) {
        if (!CCNode::init()) return false;
        this->setContentSize(size);
        this->setAnchorPoint(CCPoint{0.f, 0.f});

        // solid black
        auto black = CCLayerColor::create(ccc4(0, 0, 0, 255), size.width, size.height);
        this->addChild(black, 0);

        // gradient: texture generated once here, stretched over the screen
        if (auto tex = makeGradientTexture(size)) {
            m_glow = CCSprite::createWithTexture(tex);
            if (m_glow) {
                // straight (non-premultiplied) alpha blending, whatever the engine decided for this texture
                m_glow->setOpacityModifyRGB(false);
                m_glow->setBlendFunc(ccBlendFunc{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
                // A texture made from a pixel buffer has contentSize = pixels / CC_CONTENT_SCALE_FACTOR(), so scale from
                // the sprite's real content size (in points), not from the 256 px buffer size.
                auto cs = m_glow->getContentSize();
                m_glow->setAnchorPoint(CCPoint{0.5f, 0.5f});
                m_glow->setScaleX(size.width / std::max(1.f, cs.width));
                m_glow->setScaleY(size.height / std::max(1.f, cs.height));
                m_glow->setPosition(CCPoint{size.width / 2.f, size.height / 2.f});
                m_glow->setOpacity(0); // invisible until the music is playing
                this->addChild(m_glow, 1);
            }
        } else {
            log::warn("Atlas reactive background: could not create the gradient texture");
        }
        this->applyConfig();
        this->scheduleUpdate();
        return true;
    }

    // Corner colour: grey g = 28 + 26 * intensity (0..1), blue channel g + 2 (mockup: rgb(g, g, g + 2)).
    void ReactiveBackground::applyConfig() {
        m_revision = settings::revision();
        if (!m_glow) return;
        float k = settings::pulseIntensity() / 100.f;
        int g = static_cast<int>(std::lround(28.f + 26.f * k));
        m_glow->setColor(ccc3(g, g, std::min(255, g + 2)));
    }

    void ReactiveBackground::onExit() {
        this->drop();
        m_level = 0.f;
        CCNode::onExit();
    }

    void ReactiveBackground::update(float dt) {
        if (m_revision != settings::revision()) this->applyConfig();

        // GD's pulse for the music that is audible in the current mode; Off / nothing playing = invisible glow.
        float pulse = 0.f;
        bool active = false;
        if (m_gdMenu ? settings::swapGdBackgrounds() : settings::reactive()) {
            this->hold();
            sample(dt);
            pulse = shared().value;
            active = shared().active;
        } else {
            this->drop();
        }
        if (!active) {
            m_level = 0.f;
        } else {
            // fast rise (the level jumps to the target), slow fall (exponential release)
            m_level = std::max(levelForPulse(pulse), m_level * std::exp(-dt / kReleaseSeconds));
        }

        if (!m_glow) return;
        float a = m_level;
        auto op = static_cast<GLubyte>(std::lround(std::clamp(a, 0.f, 1.f) * 255.f));
        if (op != m_lastOpacity) {
            m_lastOpacity = op;
            m_glow->setOpacity(op);
        }
    }
}
