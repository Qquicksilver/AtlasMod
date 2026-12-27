#include "ScrollKit.hpp"
#include "Theme.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;
namespace th = atlas::theme;

namespace atlas::ui {
    namespace {
        // Touch priorities: GD's menus use kCCMenuHandlerPriority (-128). The scrollbar and the drag bar sit above them
        // (they overlap the scroll view), ScrollLayer stays below (0) so buttons see a touch first without swallowing it.
        constexpr int kBarPriority = -129;
        constexpr int kScrollPriority = 0;
        constexpr int kFloatingPriority = -132; // above page menus, the scrollbar and the drag bar; popups stay above

        // The floating menus that are on screen right now (main thread only; each removes itself).
        std::vector<FloatingMenu*>& floating() {
            static std::vector<FloatingMenu*> list;
            return list;
        }

        bool insideNode(CCNode* node, CCTouch* touch) {
            if (!node) return false;
            auto local = node->convertToNodeSpace(touch->getLocation());
            auto size = node->getContentSize();
            return local.x >= 0.f && local.y >= 0.f && local.x <= size.width && local.y <= size.height;
        }

        // ---- scrollbar ------------------------------------------------------------------------------------------
        // Thin rounded track + silver thumb. Own implementation (not geode::Scrollbar): that one hard-codes its sprites
        // and insets (the GD-style thumb is only 1 unit wide, the Geode style is untintable by palette), registers its
        // touch at priority 0 behind the ScrollLayer, and cannot be hidden when the content fits.
        class ScrollBar : public CCLayer {
        public:
            static ScrollBar* create(ScrollLayer* scroll, float w, float h) {
                auto ret = new ScrollBar();
                if (ret->init(scroll, w, h)) {
                    ret->autorelease();
                    return ret;
                }
                delete ret;
                return nullptr;
            }

        protected:
            Ref<ScrollLayer> m_scroll;
            NineSlice* m_track = nullptr;
            NineSlice* m_thumb = nullptr;
            float m_w = 0.f, m_h = 0.f, m_thumbH = 0.f;
            float m_grab = 0.f;
            bool m_need = false;
            bool m_drag = false;

            bool init(ScrollLayer* scroll, float w, float h) {
                if (!CCLayer::init()) return false;
                m_scroll = scroll;
                m_w = w;
                m_h = h;
                this->setContentSize({w, h});
                this->ignoreAnchorPointForPosition(true); // position = bottom-left corner

                m_track = th::rounded({w, h}, th::pal().track);
                this->addChild(m_track, 0);
                m_thumb = th::rounded({w, h}, th::pal().scrollThumb);
                this->addChild(m_thumb, 1);

                this->setTouchEnabled(true);
                this->scheduleUpdate();
                this->update(0.f);
                return true;
            }

            float maxScroll() const {
                return std::max(0.f, m_scroll->m_contentLayer->getContentHeight() - m_scroll->getContentHeight());
            }

            void update(float) override {
                float viewH = m_scroll->getContentHeight();
                float contentH = m_scroll->m_contentLayer->getContentHeight();
                m_need = contentH > viewH + 0.5f;
                this->setVisible(m_need); // hidden when the content fits
                if (!m_need) return;

                m_thumbH = std::clamp(m_h * viewH / contentH, std::min(m_h, 20.f), m_h);
                float maxS = this->maxScroll();
                float fromTop = std::clamp(m_scroll->getScrollFromTop(), 0.f, maxS);
                float f = maxS > 0.f ? fromTop / maxS : 0.f;
                m_thumb->setContentSize({m_w, m_thumbH});
                m_thumb->setPosition({0.f, (m_h - m_thumbH) * (1.f - f)});
            }

            // thumb bottom edge for a touch at local y (the grab offset keeps the thumb under the finger)
            void moveTo(float localY) {
                float range = m_h - m_thumbH;
                float maxS = this->maxScroll();
                if (range <= 0.f || maxS <= 0.f) return;
                float bottom = std::clamp(localY - m_grab, 0.f, range);
                float f = 1.f - bottom / range;
                m_scroll->scrollToFromTop(f * maxS);
            }

            bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
                if (!m_need || !this->isVisible()) return false;
                auto p = this->convertToNodeSpace(touch->getLocation());
                constexpr float kGrabPad = 7.f; // easier to hit than the 3-unit track itself
                if (p.x < -kGrabPad || p.x > m_w + kGrabPad || p.y < 0.f || p.y > m_h) return false;

                // stop a kinetic scroll that is still running (same as ScrollLayer's own touch began)
                m_scroll->m_scrollDecay = 0.f;
                m_scroll->m_scrolling = false;
                m_scroll->unschedule(schedule_selector(CCScrollLayerExt::updateScrollDecay));

                float thumbBottom = m_thumb->getPositionY();
                if (p.y >= thumbBottom && p.y <= thumbBottom + m_thumbH) m_grab = p.y - thumbBottom;
                else m_grab = m_thumbH / 2.f; // a click on the track centres the thumb there
                m_drag = true;
                this->moveTo(p.y);
                return true;
            }
            void ccTouchMoved(CCTouch* touch, CCEvent*) override {
                if (!m_drag) return;
                this->moveTo(this->convertToNodeSpace(touch->getLocation()).y);
            }
            void ccTouchEnded(CCTouch*, CCEvent*) override { m_drag = false; }
            void ccTouchCancelled(CCTouch*, CCEvent*) override { m_drag = false; }

            void registerWithTouchDispatcher() override {
                CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, kBarPriority, true);
            }

            void onEnter() override {
                CCLayer::onEnter();
                // The scroll view was added first, so it is registered by now: keep it behind the menus and this bar.
                auto dispatcher = CCDirector::get()->getTouchDispatcher();
                if (dispatcher->findHandler(m_scroll)) dispatcher->setPriority(kScrollPriority, m_scroll);
            }
        };
    }

    // ---- ScrollMenu ------------------------------------------------------------------------------------------------
    ScrollMenu* ScrollMenu::create() {
        auto ret = new ScrollMenu();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    ScrollLayer* ScrollMenu::findScroll() {
        for (auto p = this->getParent(); p; p = p->getParent()) {
            if (auto scroll = typeinfo_cast<ScrollLayer*>(p)) return scroll;
        }
        return nullptr;
    }

    void ScrollMenu::registerWithTouchDispatcher() {
        // same priority as every GD menu, but the touch is not swallowed: the ScrollLayer behind still gets it
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, kCCMenuHandlerPriority, false);
    }

    bool ScrollMenu::ccTouchBegan(CCTouch* touch, CCEvent* event) {
        m_dragged = false;
        if (FloatingMenu::covers(touch)) return false;
        // Buttons scrolled out of the view (or under the sidebar edge) must not react.
        if (auto scroll = this->findScroll()) {
            if (!insideNode(scroll, touch)) return false;
        }
        return CCMenu::ccTouchBegan(touch, event);
    }

    void ScrollMenu::ccTouchMoved(CCTouch* touch, CCEvent* event) {
        if (m_dragged) return;
        auto d = touch->getLocation() - touch->getStartLocation();
        if (d.x * d.x + d.y * d.y > kDragThreshold * kDragThreshold) {
            // It is a scroll drag now: un-press the button for good. Later moves / the release are ignored, so content
            // sliding under the finger can never select or fire another button.
            m_dragged = true;
            CCMenu::ccTouchCancelled(touch, event);
            return;
        }
        CCMenu::ccTouchMoved(touch, event);
    }

    void ScrollMenu::ccTouchEnded(CCTouch* touch, CCEvent* event) {
        if (m_dragged) {
            m_dragged = false;
            return;
        }
        CCMenu::ccTouchEnded(touch, event);
    }

    void ScrollMenu::ccTouchCancelled(CCTouch* touch, CCEvent* event) {
        if (m_dragged) {
            m_dragged = false;
            return;
        }
        CCMenu::ccTouchCancelled(touch, event);
    }

    // ---- FloatingMenu ----------------------------------------------------------------------------------------------
    FloatingMenu* FloatingMenu::create() {
        auto ret = new FloatingMenu();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    FloatingMenu::~FloatingMenu() {
        std::erase(floating(), this);
    }

    void FloatingMenu::onEnter() {
        CCMenu::onEnter();
        std::erase(floating(), this);
        floating().push_back(this);
    }

    void FloatingMenu::onExit() {
        std::erase(floating(), this);
        CCMenu::onExit();
    }

    void FloatingMenu::registerWithTouchDispatcher() {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, kFloatingPriority, true);
    }

    bool FloatingMenu::covers(CCTouch* touch) {
        for (auto menu : floating()) {
            if (!menu->isVisible() || !menu->getChildren()) continue;
            for (auto child : CCArrayExt<CCNode*>(menu->getChildren())) {
                if (child->isVisible() && insideNode(child, touch)) return true;
            }
        }
        return false;
    }

    // ---- makeScroll ------------------------------------------------------------------------------------------------
    ScrollLayer* makeScroll(CCNode* parent, CCSize viewSize, CCPoint pos, int z, float barMargin) {
        auto scroll = ScrollLayer::create(viewSize);
        // ScrollLayer is centre-anchored by default (v6): anchor it bottom-left so `pos` is its corner.
        scroll->setAnchorPoint({0.f, 0.f});
        scroll->setPosition(pos);
        parent->addChild(scroll, z);

        float barW = 3.f, pad = 6.f;
        auto bar = ScrollBar::create(scroll, barW, std::max(10.f, viewSize.height - 2.f * pad));
        bar->setPosition({pos.x + viewSize.width - barW - barMargin, pos.y + pad});
        parent->addChild(bar, z + 1);
        return scroll;
    }

    // ---- DragBar ---------------------------------------------------------------------------------------------------
    DragBar* DragBar::create(float width, float t, CCNode* view, std::function<void(float)> onChange) {
        auto ret = new DragBar();
        if (ret->init(width, t, view, std::move(onChange))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool DragBar::init(float w, float t, CCNode* view, std::function<void(float)> onChange) {
        if (!CCLayer::init()) return false;
        m_w = w;
        m_view = view;
        m_cb = std::move(onChange);
        this->setContentSize({w, 16.f});
        this->ignoreAnchorPointForPosition(true);

        auto track = th::panel({w, 6.f}, th::pal().track, th::pal().borderField);
        track->setPosition({0.f, 5.f});
        this->addChild(track, 0);

        m_knob = CCNode::create();
        this->addChild(m_knob, 3);
        // drawCircle, never drawDot (GD draws dots as squares)
        auto knob = CCDrawNode::create();
        ccColor4F none = ccc4f(0.f, 0.f, 0.f, 0.f);
        knob->drawCircle({0.f, 0.f}, 6.f, th::c4f(th::accent()), 0.f, none, 24);
        knob->drawCircle({0.f, 0.f}, 4.2f, th::c4f(th::pal().knob), 0.f, none, 24);
        m_knob->addChild(knob);
        m_knob->setPositionY(8.f);

        this->setT(t);
        this->setTouchEnabled(true);
        return true;
    }

    void DragBar::setT(float t) {
        t = std::clamp(t, 0.f, 1.f);
        if (m_fill) m_fill->removeFromParentAndCleanup(true);
        m_fill = th::gradientFill({std::max(6.f, m_w * t), 6.f}, th::pal().fillA, th::pal().fillB);
        m_fill->setPosition({0.f, 5.f});
        this->addChild(m_fill, 1);
        m_knob->setPositionX(m_w * t);
    }

    void DragBar::drag(CCTouch* touch) {
        auto p = this->convertTouchToNodeSpace(touch);
        float t = std::clamp(p.x / m_w, 0.f, 1.f);
        this->setT(t);
        if (m_cb) m_cb(t);
    }

    bool DragBar::ccTouchBegan(CCTouch* touch, CCEvent*) {
        if (!this->isVisible() || !insideNode(m_view, touch) || FloatingMenu::covers(touch)) return false;
        auto p = this->convertTouchToNodeSpace(touch);
        if (p.x < -8.f || p.x > m_w + 8.f || p.y < 0.f || p.y > 16.f) return false;
        // Do not change the value yet: a scroll gesture that starts on the bar must not drag it.
        m_pending = true;
        m_drag = false;
        m_start = touch->getLocation();
        return true;
    }

    void DragBar::ccTouchMoved(CCTouch* touch, CCEvent*) {
        if (m_pending) {
            auto d = touch->getLocation() - m_start;
            if (std::fabs(d.x) > 4.f && std::fabs(d.x) > std::fabs(d.y)) { m_pending = false; m_drag = true; }
            else if (std::fabs(d.y) > 4.f) m_pending = false; // vertical: leave the value alone
        }
        if (m_drag) this->drag(touch);
    }

    void DragBar::ccTouchEnded(CCTouch* touch, CCEvent*) {
        if (m_pending) this->drag(touch); // a plain tap sets the value there
        m_pending = m_drag = false;
    }

    void DragBar::ccTouchCancelled(CCTouch*, CCEvent*) {
        m_pending = m_drag = false;
    }

    void DragBar::registerWithTouchDispatcher() {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, kBarPriority, true);
    }
}
