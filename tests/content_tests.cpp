#include "content/catalog.h"
#include <algorithm>
#include <map>
#include <iostream>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

using namespace battle;
using content::Role;

void exercise(Role role, Id special, int hp = 28) {
    const auto& data = content::catalog();
    auto pilot = data.starter(role, 7);
    CHECK(pilot.deck.size() == 10 && !pilot.preset);
    for (auto id : pilot.deck) CHECK(!data.names.at(id).empty());
    CHECK(pilot.unit.health == 14);
    std::map<Id, int> counts;
    for (auto id : pilot.deck) ++counts[id];
    const bool engineer = role == Role::Engineer;
    std::map<Id, int> expected{
        {1, engineer ? 2 : 1}, {2, 1}, {3, 2}, {4, engineer ? 3 : 1}, {5, engineer ? 1 : 3}, {special, 1}};
    if (!engineer) expected[8] = 1;
    CHECK(counts == expected);
    pilot.preset = pilot.deck;
    auto& order = *pilot.preset;
    std::iter_swap(order.begin(), std::find(order.begin(), order.end(), special));
    const Actor train{Kind::Train, 8}, enemy{Kind::Enemy, 9};
    Setup setup{42, {pilot}, {train, 12}, {enemy, hp}, data.definitions, {{train, 10}}, 1};
    Battle b;
    auto open = b.start(setup);
    CHECK(open.state && open.state->hand.at(0).card.definition == special);
    auto instance = open.state->hand.at(0).card.instance;
    auto invalid = b.play({42, 7}, instance, train);
    CHECK(invalid.error != Error::None && invalid.events.empty());
    auto play = b.play({42, 7}, instance, enemy);
    CHECK(play.state && play.state->energy == 1 && play.state->enemy.health == hp - 6);
    // Only compare effect events. Energy, discard and phase events are independent.
    std::vector<Event> changes;
    for (const auto& e : play.events)
        if (e.type == EventType::Health || e.type == EventType::Shield || e.type == EventType::Poison)
            changes.push_back(e);
    const bool lethal = hp == 6;
    CHECK(changes.size() == (lethal && !engineer ? 1u : 2u));
    const auto& hit = changes[engineer ? 1 : 0];
    CHECK(hit.type == EventType::Health && hit.target == enemy && hit.after == hp - 6);
    if (engineer) {
        CHECK(changes[0].type == EventType::Shield && changes[0].target == train);
        CHECK(changes[0].after == 6);
    } else if (!lethal) {
        CHECK(changes[1].type == EventType::Poison && changes[1].target == enemy);
        CHECK(changes[1].after == 3);
    }
    if (lethal) {
        CHECK(play.result && play.result->outcome == Outcome::Victory);
        CHECK(play.state->enemy.poison == 0);
        return;
    }
    CHECK(!play.result);
    if (hp == 7) return;
    CHECK(play.state->train.shield == (role == Role::Engineer ? 6 : 0));
    CHECK(play.state->enemy.poison == (role == Role::Researcher ? 3 : 0));
    auto next = b.endTurn({42, 7});
    CHECK(next.state && next.state->train.health == (role == Role::Engineer ? 8 : 2));
    CHECK(next.state->enemy.health == (role == Role::Researcher ? 19 : 22));
}

int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        std::string test = argv[1];
        if (test == "engineer") {
            exercise(Role::Engineer, 6);
            exercise(Role::Engineer, 6, 6);
        } else if (test == "researcher") {
            exercise(Role::Researcher, 7);
            exercise(Role::Researcher, 7, 7);
            exercise(Role::Researcher, 7, 6);
        }
        else {
            CHECK(test == "invalid_id");
            try { content::catalog().starter(Role::Engineer, 0); }
            catch (const std::invalid_argument&) { return 0; }
            throw std::runtime_error("accepted zero player id");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
