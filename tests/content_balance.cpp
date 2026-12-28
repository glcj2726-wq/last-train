#include "content/catalog.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include "content_policy.h"

namespace {
using namespace battle;
using content::Role;
constexpr Actor train{Kind::Train, 8}, enemy{Kind::Enemy, 9};
constexpr Action me{42, 7};

struct Stats {
    int wins = 0, trainLoss = 0, playerLoss = 0, protection = 0;
    int hp = 0, durability = 0, rounds = 0;
    std::map<Id, int> uses;
};

bool protects(const CardView& card) {
    return std::any_of(card.effects.begin(), card.effects.end(), [](const Effect& e) {
        return e.type == EffectType::Shield && e.recipient == Recipient::Train;
    });
}

using simulation::choose;

void run(Stats& stats, Role role, bool defend, int durability, Id seed) {
    const auto& data = content::catalog();
    const auto pilot = data.starter(role, me.playerId);
    Battle b;
    auto reply = b.start({me.battleId, {pilot}, {train, durability}, {enemy, 28}, data.definitions,
                          {{train, 10}, {pilot.unit.actor, 9}}, seed});
    if (!reply.state) throw std::runtime_error("Invalid setup");
    const auto& hand = reply.state->hand;
    stats.protection += std::any_of(hand.begin(), hand.end(), protects);
    for (int step = 0; !reply.result; ++step) {
        if (!reply.state || step >= 200) throw std::runtime_error("Invalid state or action limit");
        const auto& v = *reply.state;
        const auto* pick = v.enemy.poison >= v.enemy.health ? nullptr : choose(v, defend);
        if (pick) {
            ++stats.uses[pick->card.definition];
            std::optional<Actor> selected;
            if (!pick->choices.empty()) selected = pick->choices.front();
            reply = b.play(me, pick->card.instance, selected);
        } else {
            reply = b.endTurn(me);
        }
        if (reply.error != Error::None) throw std::runtime_error("Rejected simulation action");
    }
    const auto& result = *reply.result;
    stats.wins += result.outcome == Outcome::Victory;
    stats.trainLoss += result.outcome == Outcome::TrainLost;
    stats.playerLoss += result.outcome == Outcome::PlayerLost;
    stats.hp += result.playerHealth;
    stats.durability += result.durability;
    stats.rounds += static_cast<int>(reply.state.value().round);
}
} // namespace

int main() {
    try {
        constexpr int n = 1000;
        std::cout << "role,priority,start_train,games,wins,win_pct,train_loss,player_loss,opening_guard_pct,"
                     "mean_hp,mean_train,mean_rounds";
        for (auto& entry : content::catalog().definitions) std::cout << ",uses_" << entry.first;
        std::cout << std::fixed << std::setprecision(3) << '\n';
        for (int durability : {12, 8}) {
            for (auto role : {Role::Engineer, Role::Researcher}) {
                for (bool defend : {true, false}) {
                    Stats s;
                    for (Id seed = 1; seed <= n; ++seed) run(s, role, defend, durability, seed);
                    if (s.wins + s.trainLoss + s.playerLoss != n) return 1;
                    std::cout << (role == Role::Engineer ? "engineer" : "researcher")
                              << (defend ? ",guard," : ",attack,") << durability << ',' << n << ',' << s.wins << ','
                              << 100.0 * s.wins / n << ',' << s.trainLoss << ',' << s.playerLoss << ','
                              << 100.0 * s.protection / n << ',' << double(s.hp) / n << ','
                              << double(s.durability) / n << ',' << double(s.rounds) / n;
                    for (auto& entry : content::catalog().definitions) std::cout << ',' << s.uses[entry.first];
                    std::cout << '\n';
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
