#pragma once
#include "core/battle.h"
#include <algorithm>
#include <tuple>

namespace simulation {
using namespace battle;
// Greedy, only looking at the visible hand and the current intent. No future draws.
inline const CardView* choose(const View& v, bool defend) {
    const auto& intent = v.intent.value();
    const bool onTrain = intent.target == v.train.actor;
    const auto recipient = onTrain ? Recipient::Train : Recipient::Self;
    const auto& target = onTrain ? v.train : v.player;
    const int exposed = !onTrain && !(intent.target == v.player.actor) ? 0 : std::max(0, intent.damage - target.shield);
    std::tuple<bool, int, int, int> best{};
    const CardView* pick = nullptr;
    for (const auto& card : v.hand) {
        if (card.cost > v.energy) continue;
        int attack = 0, shield = 0;
        for (const auto& e : card.effects) {
            if (e.type == EffectType::Shield && e.recipient == recipient) shield += e.amount;
            if (e.type == EffectType::Damage || e.type == EffectType::Poison) attack += e.amount;
        }
        shield = std::min(shield, exposed);
        if (!attack && !shield) continue;
        const auto rank = std::make_tuple(attack + v.enemy.poison >= v.enemy.health,
            defend ? shield : attack, defend ? attack : shield, -card.cost);
        if (!pick || rank > best) { pick = &card; best = rank; }
    }
    return pick;
}

} // namespace simulation
