#pragma once
#include "content/catalog.h"

namespace content {
enum class Relic : battle::Id { Armor = 1, Amplifier = 2, Battery = 3 };
struct Label {
    std::string name, description, artId;
};
Label roleLabel(Role role);
Label relicLabel(Relic relic);
Label cardLabel(battle::Id definition, const std::vector<battle::Effect>& preview);
std::vector<battle::Id> rewardPool(Role role);

constexpr battle::Id catalystId = 8;
constexpr int catalystCost = 1;
Label catalystLabel();
// UI preview only: raw damage before shield, clamped to the core's int range.
int catalystPreview(int poison);

enum class Change { TrainShield, Poison, Repair, ShieldAfterReset, Detonate };
struct Request {
    Change change;
    battle::Actor target;
    int amount; // Detonate: normal damage per consumed stack, not total damage.
    std::optional<Relic> relic; // Empty for character abilities.
};
struct Plan {
    int nextParts;
    std::vector<Request> requests;
};

// Transient snapshot at the event, not the final view returned by endTurn().
struct Context {
    battle::Actor owner, train, enemy;
    int parts, durability, maxDurability, energy;
    std::vector<battle::Effect> playedEffects{}; // Actual effects for Played only.
};

// One instance per player. Core stores counters and dispatches each event once.
class Loadout {
public:
    Loadout(Role role, std::vector<Relic> equipment);
    Plan onEvent(const Context& state, const battle::Event& event) const;
    // Eligibility only. Core still checks turn, card ownership, cost and target.
    std::optional<Request> catalyst(const battle::Unit& enemy) const;
private:
    Role role_;
    std::vector<Relic> equipment_;
};
} // namespace content
