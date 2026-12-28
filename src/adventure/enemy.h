#pragma once

#include "core/battle.h"

namespace adventure {

enum class EnemyType { Raider, TrackBreaker, ArmoredCommander };

// Unit identity belongs to the encounter, independently of enemy type.
void configureEnemy(battle::Setup& setup, EnemyType type, battle::Id enemyId);

} // namespace adventure
