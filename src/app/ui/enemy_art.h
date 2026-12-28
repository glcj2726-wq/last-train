#pragma once

#include "adventure/enemy.h"
#include "cocos2d.h"
#include <string>

namespace railui {

// Artwork coordinates only. Portrait crops use source pixels; muzzle is relative
// to the painted sprite's lower left. Health and intent always come from the view.
struct EnemyArt {
    adventure::EnemyType type;
    std::string name;
    const char* image;
    float centerX, width, intentY;
    cocos2d::Rect portrait;
    cocos2d::Vec2 muzzle;
};

const EnemyArt* enemyArt(adventure::EnemyType type);

} // namespace railui
