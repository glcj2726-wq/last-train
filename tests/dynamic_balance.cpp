#include "content_policy.h"
#include "adventure/raider_behavior.h"
#include "content/battle_adapter.h"
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
using namespace battle;
using content::Relic;
struct Mode {
    const char* name;
    bool active;
    std::vector<Relic> equipment;
    bool swap = false;
};
struct Stats {
    int wins = 0, lostTrain = 0, lostPlayer = 0, rounds = 0, remaining = 0, firstLoss = 0;
};

void simulate(Stats& stats, int team, const Mode& mode, bool guard, int durability, Id seed) {
    Setup s;
    s.battleId = 42;
    s.seed = seed;
    s.train = {{Kind::Train, 8}, durability};
    s.maxTrainDurability = 12;
    s.definitions = content::catalog().definitions;
    adventure::configureRaider(s, 9);
    for (Id role : {1u, 2u}) {
        if (!(team & role)) continue;
        Id player = role == 1 ? 7 : 3;
        auto p = mode.active ? content::makeStarter(player, role, mode.equipment)
                             : content::catalog().starter(content::roleFromId(role), player);
        if (mode.swap && role == 2) {
            auto it = std::find(p.deck.begin(), p.deck.end(), 3);
            if (it == p.deck.end()) throw std::runtime_error("No guard to replace");
            *it = 4; // Local copy only.
        }
        s.players.push_back(p);
    }
    Battle battle;
    auto r = battle.start(s);
    std::size_t seat = 0;
    for (int step = 0; !r.result; ++step) {
        if (step >= 200 || r.error != Error::None) throw std::runtime_error("Action rejected or timed out");
        Action actor{s.battleId, s.players[seat].unit.actor.id};
        const auto v = battle.view(actor).value();
        const auto* pick = v.enemy.poison >= v.enemy.health ? nullptr : simulation::choose(v, guard);
        if (!pick) {
            r = battle.endTurn(actor);
            seat = (seat + 1) % s.players.size();
        } else {
            std::optional<Actor> target;
            if (!pick->choices.empty()) target = pick->choices.front();
            r = battle.play(actor, pick->card.instance, target);
        }
    }
    auto result = r.result.value();
    auto round = static_cast<int>(r.state.value().round);
    stats.wins += result.outcome == Outcome::Victory;
    stats.lostTrain += result.outcome == Outcome::TrainLost;
    stats.lostPlayer += result.outcome == Outcome::PlayerLost;
    stats.firstLoss += result.outcome != Outcome::Victory && round == 1;
    stats.remaining += result.durability;
    stats.rounds += round;
}
} // namespace

int main() {
    constexpr int n = 1000;
    const Mode modes[] = {{"plain", false, {}}, {"ability", true, {}},
        {"armor", true, {Relic::Armor}}, {"amplifier", true, {Relic::Amplifier}},
        {"battery", true, {Relic::Battery}},
        {"all", true, {Relic::Armor, Relic::Amplifier, Relic::Battery}},
        {"swap", true, {}, true}};
    std::cout << "team,train,policy,mode,runs,wins,train_losses,player_losses,first_round_losses,mean_train,mean_rounds\n"
              << std::fixed << std::setprecision(3);
    try {
        for (int team : {1, 2, 3}) for (int hp : {12, 8}) for (bool guard : {true, false}) {
            for (const auto& mode : modes) {
                if (mode.swap && team != 2) continue;
                Stats s;
                for (Id seed = 1; seed <= n; ++seed) simulate(s, team, mode, guard, hp, seed);
                if (s.wins + s.lostTrain + s.lostPlayer != n) return 1;
                std::cout << (team == 1 ? "engineer" : team == 2 ? "researcher" : "duo")
                          << ',' << hp << ',' << (guard ? "guard" : "attack") << ',' << mode.name
                          << ',' << n << ',' << s.wins << ',' << s.lostTrain << ',' << s.lostPlayer
                          << ',' << s.firstLoss << ',' << double(s.remaining)/n << ',' << double(s.rounds)/n << '\n';
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
