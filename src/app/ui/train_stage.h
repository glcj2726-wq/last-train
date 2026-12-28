#pragma once
#include "app/ui/components.h"
#include "app/ui/enemy_art.h"
#include <array>
#include <vector>

namespace railui {
// Static painted scenery shared by the gallery and the playable scene.
class TrainStage : public cocos2d::Scene {
protected:
    bool init() override;
    bool initCockpit();
    bool initMovingBattle(const EnemyArt& art);
    cocos2d::Sprite* enemySprite_ = nullptr;
    void advanceBattle(float dt, bool running, float chase, cocos2d::Vec2 shake);
    void resetBattleMotion();
    void setBattleCrew(bool engineer, bool researcher);
    void text(const std::string& str, float x, float top, float px);
    void plaque(float x, float top, float w, float h, bool enemy = false);
    Skin skin_;
    cocos2d::Node* hud_ = nullptr;
private:
    bool buildStage(bool cockpit, const EnemyArt* opponent = nullptr);
    cocos2d::Sprite* layer(const char* path, float left, float top, float width,
                           cocos2d::Node* parent = nullptr);
    using Tiles = std::array<cocos2d::Sprite*, 3>;
    Tiles skyline_{}, ruins_{}, track_{};
    cocos2d::Node *world_ = nullptr, *train_ = nullptr, *enemy_ = nullptr;
    std::array<cocos2d::Sprite*, 4> puffs_{};
    cocos2d::Sprite *engineer_ = nullptr, *researcher_ = nullptr;
    std::vector<cocos2d::DrawNode*> wheels_;
    cocos2d::DrawNode* rods_ = nullptr;
    float distance_ = 0, clock_ = 0, speed_ = 1;
};
} // namespace railui
