#pragma once

#include <Geode/Geode.hpp>

// A translucent rounded surface for the Reactive Background mode: a fill at a changeable opacity (so the "Panel opacity"
// slider applies live, without rebuilding the page) plus an optional 1 unit ring in the border colour at 80 % alpha
// (like the mockup's rgba borders). Drawn with CCDrawNode, so every translucent colour is premultiplied.
// Independent of Theme.hpp: th::panel() / th::surfaceRect() create these when th::reactive() is on.
namespace atlas::ui {
    class Surface : public cocos2d::CCNode {
    public:
        // radius <= 0 = square corners; `ring` draws the border. Anchored bottom-left, content size = size.
        static Surface* create(cocos2d::CCSize size, cocos2d::ccColor3B fill, cocos2d::ccColor3B border, float alpha,
                               float radius, bool ring);

        // Every live Surface gets this fill opacity (0..1).
        static void setAlphaAll(float alpha);

        ~Surface() override;

    protected:
        bool init(cocos2d::CCSize size, cocos2d::ccColor3B fill, cocos2d::ccColor3B border, float alpha, float radius,
                  bool ring);
        void setFillAlpha(float alpha);
        void redraw();
        int outline(cocos2d::CCPoint* out) const;

        cocos2d::CCDrawNode* m_fill = nullptr;
        cocos2d::ccColor3B m_color = {0, 0, 0};
        float m_alpha = 1.f;
        float m_radius = 0.f;
        cocos2d::CCSize m_size;
    };
}
