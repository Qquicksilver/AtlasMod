#pragma once

#include "../data/ProfileService.hpp"

#include <Geode/Geode.hpp>
#include <string>

// One player in a list: a card with a GD icon, a name, a muted line and the two round buttons (GD profile, Atlas).
// Shared by the List tab's Player List and the Players tab. Rows are updated IN PLACE when a GD lookup answers (no
// button is ever removed while it may be touched).
namespace atlas::ui {
    struct PlayerRowSpec {
        float s = 1.f;              // design -> GD units
        float width = 1016.f;       // design units, as are all values below
        float height = 76.f;
        float iconX = 104.f;        // left edge of the icon box
        float iconBox = 56.f;
        float nameTop = 26.f;       // centre of the name / muted line, measured from the card's top
        float subTop = 52.f;
        float namePx = 20.f;
        bool highlight = false;     // stronger border (top three)
        std::string name;
        int tag = 0;                // tag of both buttons
        cocos2d::CCObject* target = nullptr;
        cocos2d::SEL_MenuHandler onGD = nullptr;
        cocos2d::SEL_MenuHandler onAtlas = nullptr;
    };

    struct PlayerRowParts {
        cocos2d::CCNode* row = nullptr;          // the card (real content size, anchor 0,0); the caller positions it
        cocos2d::CCNode* iconHolder = nullptr;
        cocos2d::CCNode* placeholder = nullptr;
        cocos2d::CCNode* icon = nullptr;
        cocos2d::CCLabelBMFont* nameLabel = nullptr;
        cocos2d::CCLabelBMFont* sub = nullptr;
        ::CCMenuItemSpriteExtra* gdBtn = nullptr;
        ::CCMenuItemSpriteExtra* atlasBtn = nullptr;
        cocos2d::CCNode* gdDim = nullptr;        // dark disc over a disabled button
        cocos2d::CCNode* atlasDim = nullptr;
        float subScale = 1.f;
        float textMaxW = 0.f;                    // GD units: width of the name / line column
        float iconBox = 0.f;                     // GD units
    };

    // Both buttons start disabled.
    PlayerRowParts buildPlayerRow(PlayerRowSpec const& spec);

    void setPlayerLine(PlayerRowParts& parts, std::string const& line);
    void enableGDButton(PlayerRowParts& parts);
    // Draws the player's icon and enables both buttons.
    void showPlayer(PlayerRowParts& parts, profile::ViewedPlayer const& player);

    // GD's own profile popup on top of the running scene.
    void openGDProfile(int accountID);
}
