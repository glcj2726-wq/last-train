#pragma once
#include "core/battle.h"

namespace adventure {
// Called by the single-player crew selector. Other modes keep their own scenes.
void startEscort(battle::Id roleId);
}
