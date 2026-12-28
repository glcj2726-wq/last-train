#pragma once

#include "core/battle.h"

namespace adventure {

// Configure only the enemy and its intent source. Battle::start validates the ID.
void configureRaider(battle::Setup& setup, battle::Id enemyId);

class RaiderBehavior final : public battle::EnemyBehavior {
public:
    battle::Intent chooseIntent(const battle::IntentContext& ctx) const override;
};

}  // namespace adventure
