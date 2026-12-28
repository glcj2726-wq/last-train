#pragma once
#include "app/battle_session.h"
#include "app/ui/train_stage.h"

struct LocalBattleOptions {
    std::uint32_t seed = 2026;
    battle::Id roleId = 1;
    bool coopDemo = false;
    bool demoRelics = false;
};

cocos2d::Scene* createBattleScene(const LocalBattleOptions& options);

// The adventure owns progression. Invalid setup or an empty callback returns nullptr.
// The result is delivered once on the game thread after the player confirms it.
cocos2d::Scene* createAdventureBattleScene(
    app::Seat seat, app::TrainCondition train, std::uint32_t seed,
    std::function<void(battle::Result)> onFinished,
    adventure::EnemyType enemyType = adventure::EnemyType::Raider);

// The room owns transport. Call the scene on the Cocos thread while it is alive.
class SessionBattleScene : public railui::TrainStage {
public:
    virtual bool enter(battle::Id confirmedBattle, const app::Update& opening) = 0;
    virtual bool receive(const app::Update& update) = 0;
};

SessionBattleScene* createSessionBattleScene(battle::Id local, app::BattleSession::Send send,
                                             std::function<void()> returnToRoom);
