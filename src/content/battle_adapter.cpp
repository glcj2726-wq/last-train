#include "content/battle_adapter.h"
#include <memory>
#include <stdexcept>
#include <utility>

namespace content {
namespace {
battle::AbilityChange translate(Change change) {
    using Target = battle::AbilityChange;
    switch (change) {
    case Change::TrainShield: return Target::TrainShield;
    case Change::Repair: return Target::Repair;
    case Change::Poison: return Target::Poison;
    case Change::ShieldAfterReset: return Target::ShieldAfterReset;
    case Change::Detonate: break; // Requires special-card validation before spending energy.
    }
    throw std::logic_error("Unsupported ability request");
}

class LoadoutAdapter final : public battle::PlayerAbility {
public:
    explicit LoadoutAdapter(Loadout kit) : kit_(std::move(kit)) {}

    std::optional<battle::AbilityRequest> catalyst(const battle::Unit& enemy) const override {
        const auto request = kit_.catalyst(enemy);
        if (!request) return std::nullopt;
        return battle::AbilityRequest{battle::AbilityChange::Detonate, request->target,
                                      request->amount, std::nullopt};
    }

    battle::AbilityPlan onEvent(const battle::AbilityContext& s,
                                const battle::Event& event) const override {
        const auto plan = kit_.onEvent({s.owner.actor, s.train.actor, s.enemy.actor,
            s.parts, s.train.health, s.maxTrainDurability, s.energy, s.playedEffects}, event);
        battle::AbilityPlan result{plan.nextParts, {}};
        for (const auto& request : plan.requests) {
            battle::AbilityRequest next{translate(request.change), request.target, request.amount};
            if (request.relic) next.relicId = static_cast<battle::Id>(*request.relic);
            result.requests.push_back(next);
        }
        return result;
    }
private:
    Loadout kit_;
};
} // namespace

Role roleFromId(battle::Id id) {
    switch (id) {
    case 1: return Role::Engineer;
    case 2: return Role::Researcher;
    default: throw std::invalid_argument("Invalid room role ID");
    }
}

void bindAbilities(battle::PlayerSetup& player, battle::Id roleId,
                   const std::vector<Relic>& equipment) {
    // Validate and capture an immutable copy before changing any setup field.
    Loadout kit(roleFromId(roleId), equipment);
    std::vector<battle::Id> ids;
    for (auto relic : equipment) ids.push_back(static_cast<battle::Id>(relic));
    player.makePlayerAbility = [kit = std::move(kit)] {
        return std::make_unique<LoadoutAdapter>(kit);
    };
    player.roleId = roleId;
    player.relicIds = std::move(ids);
}

battle::PlayerSetup makeStarter(battle::Id playerId, battle::Id roleId,
                                const std::vector<Relic>& equipment) {
    auto player = catalog().starter(roleFromId(roleId), playerId);
    bindAbilities(player, roleId, equipment);
    return player;
}
} // namespace content
