#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/ScrollLayer.hpp>

#include <functional>

// Shared scrolling pieces for every scrollable Atlas page (Profile, Advisor, Goals, List, Settings).
//
//  - makeScroll(): a geode::ScrollLayer anchored bottom-left + a themed scrollbar on its right edge. The mouse wheel is
//    handled by ScrollLayer itself (ScrollLayer::scrollWheel, loader/src/ui/nodes/ScrollLayer.cpp:113-125: enabled by
//    default, only while the mouse is inside the view).
//  - ScrollMenu: a CCMenu for buttons inside scroll content. It does NOT swallow the touch, so the ScrollLayer behind it
//    still gets it and scrolls; the pressed button is cancelled as soon as the finger moved more than a few points, so
//    a drag never fires a button. A tap (no real movement) still presses it.
namespace atlas::ui {
    class ScrollMenu : public cocos2d::CCMenu {
    public:
        static ScrollMenu* create();

        bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void registerWithTouchDispatcher() override;

        // Movement (GD points) after which a press turns into a scroll drag.
        static constexpr float kDragThreshold = 6.f;

    protected:
        geode::ScrollLayer* findScroll();
        bool m_dragged = false;
    };

    // A menu for buttons that float above a page (the "Update Atlas" button). It takes its touches before every menu and
    // scroll view below and swallows them. ScrollMenu and DragBar also ignore a touch that is on one of its buttons, so
    // nothing underneath reacts even if the dispatcher orders the handlers differently (GD's forced popup priorities).
    class FloatingMenu : public cocos2d::CCMenu {
    public:
        static FloatingMenu* create();
        static bool covers(cocos2d::CCTouch* touch); // is the touch on a visible floating button?

        ~FloatingMenu() override;
        void onEnter() override;
        void onExit() override;
        void registerWithTouchDispatcher() override;
    };

    // Creates the scroll view of `viewSize` at `pos` (bottom-left corner) inside `parent` at `z`, plus its scrollbar at
    // z + 1. `barMargin` is the gap between the scrollbar and the view's right edge.
    geode::ScrollLayer* makeScroll(cocos2d::CCNode* parent, cocos2d::CCSize viewSize, cocos2d::CCPoint pos, int z,
                                   float barMargin);

    // A thin horizontal drag bar (track + knob), 0..1, with Mythril Recorder's gesture rule (UI.cpp:1474-1552): a vertical
    // swipe that starts on it is a scroll, not a value change. `view` limits the touch to the scroll view.
    class DragBar : public cocos2d::CCLayer {
    public:
        static DragBar* create(float width, float t, cocos2d::CCNode* view, std::function<void(float)> onChange);
        void setT(float t);

    protected:
        bool init(float width, float t, cocos2d::CCNode* view, std::function<void(float)> onChange);
        bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
        void registerWithTouchDispatcher() override;
        void drag(cocos2d::CCTouch* touch);

        geode::Ref<cocos2d::CCNode> m_view;
        float m_w = 0.f;
        bool m_drag = false;
        bool m_pending = false;
        cocos2d::CCPoint m_start;
        std::function<void(float)> m_cb;
        cocos2d::CCNode* m_fill = nullptr;
        cocos2d::CCNode* m_knob = nullptr;
    };
}
