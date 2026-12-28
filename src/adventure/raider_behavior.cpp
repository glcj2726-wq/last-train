#include "adventure/raider_behavior.h"

#include <algorithm>
#include <memory>

namespace adventure {

void configureRaider(battle::Setup& setup, battle::Id enemyId) {
    setup.enemy = {{battle::Kind::Enemy, enemyId}, 28};
    setup.intents.clear();
    setup.makeEnemyBehavior = [] { return std::make_unique<RaiderBehavior>(); };
}

battle::Intent RaiderBehavior::chooseIntent(const battle::IntentContext& ctx) const {
    // The opening salvo always targets the train, even after a costly encounter.
    if (ctx.round == 1) return {ctx.train.actor, 10};

    constexpr int pursuitThreshold = 4;
    if (ctx.train.health <= pursuitThreshold) return {ctx.train.actor, 4};

    // Legacy single-player callers may supply only ctx.player.
    if (ctx.players.empty()) return {ctx.player.actor, 9};
    // min_element keeps the first matching player in encounter order on ties.
    const auto target = std::min_element(ctx.players.begin(), ctx.players.end(),
        [](const battle::Unit& a, const battle::Unit& b) { return a.health < b.health; });
    return {target->actor, 9};
}

}  // namespace adventure
