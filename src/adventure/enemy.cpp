#include "adventure/enemy.h"
#include "adventure/raider_behavior.h"

#include <memory>
#include <stdexcept>

namespace adventure {
namespace {
class TrackBreakerBehavior final : public battle::EnemyBehavior {
public:
    battle::Intent chooseIntent(const battle::IntentContext& ctx) const override {
        if (ctx.round == 1) return {ctx.train.actor, 10};
        if (ctx.round % 2 == 0) return {ctx.player.actor, 4};
        return {ctx.train.actor, 8};
    }
};

class ArmoredCommanderBehavior final : public battle::EnemyBehavior {
public:
    static constexpr int health = 50;

    battle::Intent chooseIntent(const battle::IntentContext& ctx) const override {
        if (ctx.round == 1) return {ctx.train.actor, 10};
        // Battle locks this round's intent. Only the next snapshot can change it.
        if (ctx.enemy.health <= health / 2) return {ctx.train.actor, 8};
        return {ctx.player.actor, 5};
    }
};
} // namespace

void configureEnemy(battle::Setup& setup, EnemyType type, battle::Id enemyId) {
    const battle::Actor actor{battle::Kind::Enemy, enemyId};
    switch (type) {
    case EnemyType::Raider:
        return configureRaider(setup, enemyId);
    case EnemyType::TrackBreaker:
        setup.enemy = {actor, 36};
        setup.makeEnemyBehavior = [] { return std::make_unique<TrackBreakerBehavior>(); };
        break;
    case EnemyType::ArmoredCommander:
        setup.enemy = {actor, ArmoredCommanderBehavior::health, 6};
        setup.makeEnemyBehavior = [] { return std::make_unique<ArmoredCommanderBehavior>(); };
        break;
    default:
        throw std::invalid_argument("Unknown enemy type");
    }
    setup.intents.clear();
}
} // namespace adventure
