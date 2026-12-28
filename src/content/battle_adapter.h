#pragma once
#include "content/abilities.h"

namespace content {
// Stable room IDs. Zero means unselected and is not a playable role.
Role roleFromId(battle::Id id);

// Bind abilities without resetting the player's current life or acquired cards.
// Invalid roles and unknown or duplicate relics throw std::invalid_argument.
void bindAbilities(battle::PlayerSetup& player, battle::Id roleId,
                   const std::vector<Relic>& equipment = {});

// For a new adventure or a standalone encounter.
battle::PlayerSetup makeStarter(battle::Id playerId, battle::Id roleId,
                                const std::vector<Relic>& equipment = {});
} // namespace content
