#pragma once

#include "app/ui/components.h"
#include "app/ui/enemy_art.h"
#include "core/battle.h"
#include <deque>

class BattleEffects {
public:
    void attach(cocos2d::Node* parent, const railui::Skin& skin,
                const railui::EnemyArt& enemy, cocos2d::Sprite* sprite);
    void reset();
    void cover(bool hidden);
    void mark(battle::Id instance,cocos2d::Vec2 point) { launch_={{instance,point}}; }
    void update(float dt);
    void accept(const battle::Reply& reply, const battle::View* previous);
    void aim(std::optional<cocos2d::Vec2> from, bool visible);
    cocos2d::Vec2 shake() const;
    float chase() const { return chase_; }

private:
    cocos2d::Node *effects_ = nullptr, *aimLayer_ = nullptr;
    cocos2d::DrawNode* guide_ = nullptr;
    std::string font_;
    const railui::EnemyArt* enemy_ = nullptr;
    cocos2d::Sprite* enemySprite_ = nullptr;
    cocos2d::Vec2 enemyPoint(cocos2d::Vec2 fraction) const;
    cocos2d::Vec2 body(battle::Actor actor) const;
    float time_ = 0, shake_ = 0, chase_ = 0;
    struct Cue {
        float due;
        std::function<void()> run;
    };
    std::deque<Cue> pending_;
    void later(float delay, std::function<void()> finish);
    void sheet(int row, int column, int frames, cocos2d::Vec2 position,
               float width, float seconds, bool flip = false);
    void sparks(cocos2d::Vec2 position, bool big);
    void fire(battle::Actor source, battle::Actor target, bool big);
    void impact(battle::Actor target, int delta, bool poison, bool blocked, bool heavy);
    void effect(battle::Actor target, int delta, int column);
    void text(std::string label, cocos2d::Vec2 at, cocos2d::Color3B color, float size);
    void banner(const std::string& label, bool terminal, bool victory = false);
    std::optional<std::pair<battle::Id,cocos2d::Vec2>> launch_;
    std::optional<battle::Id> engineer_;
    bool paired_=false;
    void pulse(cocos2d::Vec2 center,cocos2d::Color4F color,float radius);
    void cardTrail(bool intoHand,cocos2d::Vec2 hand,battle::Id definition,bool played=false);
};
