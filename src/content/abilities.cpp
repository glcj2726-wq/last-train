#include "content/abilities.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace content {
using namespace battle;

Label roleLabel(Role role) {
    const auto& name = catalog().characters.at(role).name;
    if (role == Role::Engineer)
        return {name, "每打出一张给列车加盾的牌获得 1 个零件，集满 3 个自动消耗，修复 4 点耐久。", "role.engineer"};
    return {name, "积累中毒，用毒素催化消耗全部毒层，造成双倍层数的普通伤害。", "role.researcher"};
}

Label relicLabel(Relic relic) {
    switch (relic) {
    case Relic::Armor: return {"废旧装甲", "战斗开始时，列车获得 6 点护盾。", "relic.armor"};
    case Relic::Amplifier: return {"毒液增幅器", "每打出一张施毒牌，额外施加 1 层中毒。", "relic.amplifier"};
    case Relic::Battery: return {"应急电池", "回合结束时若有剩余能量，下回合清盾后列车获得 3 点护盾。", "relic.battery"};
    }
    throw std::invalid_argument("Unknown relic");
}

namespace { constexpr int damagePerStack = 2; }

int catalystPreview(int poison) {
    if (poison <= 0) return 0;
    const int limit = (std::numeric_limits<int>::max)();
    return poison > limit / damagePerStack ? limit : poison * damagePerStack;
}

Label catalystLabel() {
    return {"毒素催化", "有毒时清空全部毒层，每层造成 2 点伤害（可抵盾）", "card.8"};
}

Label cardLabel(Id id, const std::vector<Effect>& preview) {
    if (id == catalystId) return catalystLabel();
    Label label{catalog().names.at(id), "", "card." + std::to_string(id)};
    for (const auto& e : preview) {
        if (!label.description.empty()) label.description += "，";
        const auto n = std::to_string(e.amount);
        switch (e.type) {
        case EffectType::Detonate: return catalystLabel();
        case EffectType::Damage: label.description += "对敌人造成 " + n + " 点伤害"; break;
        case EffectType::Poison: label.description += "对敌人施加 " + n + " 层中毒"; break;
        case EffectType::Shield:
            label.description += e.recipient == Recipient::Train ? "列车" : "自己";
            label.description += "获得 " + n + " 点护盾";
            break;
        }
    }
    return label;
}

std::vector<Id> rewardPool(Role role) {
    // First five cards are shared. Every current starter deck contains all eligible types.
    auto ids = catalog().characters.at(role).deck;
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

Loadout::Loadout(Role role, std::vector<Relic> equipment)
    : role_(role), equipment_(std::move(equipment)) {
    if (!catalog().characters.count(role)) throw std::invalid_argument("Unknown role");
    for (auto it = equipment_.begin(); it != equipment_.end(); ++it) {
        relicLabel(*it);
        if (std::find(equipment_.begin(), it, *it) != it)
            throw std::invalid_argument("Duplicate relic");
    }
}

Plan Loadout::onEvent(const Context& s, const Event& event) const {
    if (s.parts < 0 || s.parts >= 3 || s.durability < 0 ||
        s.maxDurability < s.durability || s.energy < 0 ||
        s.owner.kind != Kind::Player || !s.owner.id ||
        s.train.kind != Kind::Train || s.enemy.kind != Kind::Enemy)
        throw std::invalid_argument("Invalid ability context");
    Plan plan{s.parts, {}};
    if (event.type == EventType::Started) plan.nextParts = 0;
    if (s.durability == 0) return plan;
    bool poison = false;
    if (event.type == EventType::Played) {
        if (!(event.source == s.owner) || !event.card)
            return plan;
        bool protects = false;
        for (const auto& e : s.playedEffects) {
            if (e.amount <= 0) continue;
            protects |= e.type == EffectType::Shield && e.recipient == Recipient::Train;
            poison |= e.type == EffectType::Poison && e.recipient == Recipient::SelectedEnemy;
        }
        if (role_ == Role::Engineer && protects) ++plan.nextParts;
        if (plan.nextParts == 3) {
            plan.nextParts = 0;
            const int repair = std::min(4, s.maxDurability - s.durability);
            if (repair > 0) plan.requests.push_back({Change::Repair, s.train, repair, std::nullopt});
        }
    }
    for (auto relic : equipment_) {
        if (relic == Relic::Armor && event.type == EventType::Started)
            plan.requests.push_back({Change::TrainShield, s.train, 6, relic});
        if (relic == Relic::Amplifier && poison)
            plan.requests.push_back({Change::Poison, s.enemy, 1, relic});
        if (relic == Relic::Battery && event.type == EventType::RoundEnded && s.energy > 0)
            plan.requests.push_back({Change::ShieldAfterReset, s.train, 3, relic});
    }
    return plan;
}

std::optional<Request> Loadout::catalyst(const Unit& enemy) const {
    if (role_ != Role::Researcher || enemy.actor.kind != Kind::Enemy ||
        enemy.health <= 0 || enemy.poison <= 0) return std::nullopt;
    // One atomic request: consume all stacks and apply shieldable damage.
    return Request{Change::Detonate, enemy.actor, damagePerStack, std::nullopt};
}
} // namespace content
