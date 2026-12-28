#pragma once
#include "core/battle.h"
#include <string>

namespace content {
enum class Role { Engineer, Researcher };

struct Character {
    std::string name;
    int health;
    std::vector<battle::Id> deck;
};

struct Catalog {
    std::map<battle::Id, std::string> names;
    std::map<battle::Id, battle::Definition> definitions;
    std::map<Role, Character> characters;

    // Only for a new run. Adventure owns persistent health and deck changes.
    battle::PlayerSetup starter(Role role, battle::Id playerId) const;
};

const Catalog& catalog();
} // namespace content
