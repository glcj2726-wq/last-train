#include "content/battle_adapter.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace battle;
using content::Relic;
using content::makeStarter;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::to_string(__LINE__) + ": " #x); } while (false)
constexpr Action a{42, 7}, b{42, 3};
constexpr Actor train{Kind::Train, 8}, enemy{Kind::Enemy, 9};

Setup setup(std::vector<PlayerSetup> players) {
    Setup s;
    s.battleId = a.battleId;
    s.players = std::move(players);
    s.train = {train, 8};
    s.maxTrainDurability = 12;
    s.enemy = {enemy, 28};
    s.intents = {{train, 1}};
    s.definitions = content::catalog().definitions;
    return s;
}

void hand(PlayerSetup& p, std::vector<Id> cards) {
    p.deck = cards;
    p.preset = cards;
}

View ok(const Reply& reply) {
    CHECK(reply.error == Error::None && reply.state);
    return *reply.state;
}

Reply play(Battle& battle, Action player, Id id) {
    const auto v = battle.view(player).value();
    for (const auto& c : v.hand) {
        if (c.card.definition != id) continue;
        std::optional<Actor> target;
        if (!c.choices.empty()) target = c.choices.front();
        return battle.play(player, c.card.instance, target);
    }
    throw std::runtime_error("Card missing");
}

void denyCatalyst(Battle& battle, Action player) {
    const auto before = battle.view(player).value();
    const auto denied = play(battle, player, content::catalystId);
    CHECK(denied.error == Error::ConditionNotMet && denied.events.empty() && !denied.state);
    const auto after = battle.view(player).value();
    CHECK(after.version == before.version && after.energy == before.energy);
    CHECK(after.discardCount == before.discardCount && after.hand.size() == before.hand.size());
    CHECK(after.enemy.poison == before.enemy.poison && after.enemy.health == before.enemy.health);
    for (std::size_t i = 0; i < after.hand.size(); ++i)
        CHECK(before.hand[i].card.instance == after.hand[i].card.instance);
}

void catalyst() {
    auto p = makeStarter(a.playerId, 2);
    p.preset = p.deck;
    auto& order = *p.preset;
    std::iter_swap(order.begin(), std::find(order.begin(), order.end(), content::catalystId));
    std::iter_swap(order.begin() + 1, std::find(order.begin(), order.end(), 5));
    std::iter_swap(order.begin() + 2, std::find(order.begin() + 2, order.end(), 5));
    Battle battle;
    auto v = ok(battle.start(setup({p})));
    CHECK(v.hand.front().effects.front().amount == 0);
    denyCatalyst(battle, a);
    v = ok(play(battle, a, 5));
    CHECK(v.enemy.poison == 4 && v.hand.front().effects.front().amount == 8);
    v = ok(play(battle, a, content::catalystId));
    CHECK(v.energy == 1 && v.enemy.poison == 0 && v.enemy.health == 20);
    ok(play(battle, a, 5));
    v = ok(battle.endTurn(a));
    CHECK(v.enemy.health == 16 && v.enemy.poison == 3);
}

void catalystCoop() {
    auto s = setup({makeStarter(a.playerId, 1), makeStarter(b.playerId, 2)});
    // Give the engineer both special cards to test ownership beyond pool filtering.
    for (auto& p : s.players) hand(p, {8, 7, 3, 4});
    s.enemy.shield = 16; // Two corrosive shots take 12 shield and apply six stacks.
    Battle battle;
    ok(battle.start(s));
    ok(play(battle, a, 7));
    ok(play(battle, b, 7));
    denyCatalyst(battle, a);
    const auto v = battle.view(b).value();
    CHECK(v.enemy.shield == 4 && v.enemy.poison == 6 && v.enemy.health == 28);
    CHECK(v.hand.front().effects.front().amount == 12);
    const auto hit = ok(play(battle, b, 8));
    CHECK(hit.enemy.poison == 0 && hit.enemy.shield == 0 && hit.enemy.health == 20);
    CHECK(hit.energy == 0 && battle.view(a)->enemy.health == 20);
}

void binding() {
    std::vector<Relic> equipment{Relic::Battery, Relic::Armor};
    auto p = makeStarter(a.playerId, 1, equipment);
    equipment.clear();
    CHECK(p.roleId == 1 && p.relicIds == std::vector<Id>({3, 1}));
    CHECK(p.deck == content::catalog().characters.at(content::Role::Engineer).deck);
    auto first = p.makePlayerAbility();
    auto second = p.makePlayerAbility();
    CHECK(first && second && first.get() != second.get());
    Battle battle;
    CHECK(ok(battle.start(setup({p}))).train.shield == 6);
    p.unit.health = 5;
    p.deck.push_back(2);
    content::bindAbilities(p, 1, {});
    CHECK(p.deck.size() == 11 && p.unit.health == 5 && p.relicIds.empty());
    for (Id id : {0u, 99u}) {
        try { makeStarter(a.playerId, id); }
        catch (const std::invalid_argument&) { continue; }
        throw std::runtime_error("Unknown role accepted");
    }
    try { content::bindAbilities(p, 2, {Relic::Battery, Relic::Battery}); }
    catch (const std::invalid_argument&) {
        CHECK(p.roleId == 1 && p.relicIds.empty());
        return;
    }
    throw std::runtime_error("Duplicate equipment accepted");
}

void repair() {
    auto p = makeStarter(a.playerId, 1, {Relic::Armor, Relic::Amplifier, Relic::Battery});
    hand(p, {4, 4, 4, 1});
    auto s = setup({p});
    // A modified final card can trigger both the character and a relic.
    s.definitions[1] = {1, {{EffectType::Shield, Recipient::Train, 2},
                            {EffectType::Poison, Recipient::SelectedEnemy, 2},
                            {EffectType::Poison, Recipient::SelectedEnemy, 1}}};
    Battle battle;
    const auto open = battle.start(s);
    CHECK(ok(open).train.shield == 6);
    auto index = [](const Reply& r, EventType type, Id relic) {
        for (std::size_t i = 0; i < r.events.size(); ++i)
            if (r.events[i].type == type && r.events[i].relicId.value_or(0) == relic) return i;
        throw std::runtime_error("Expected event missing");
    };
    CHECK(index(open, EventType::Shield, 1) < index(open, EventType::Drew, 0));
    CHECK(ok(play(battle, a, 4)).parts == 1);
    CHECK(ok(play(battle, a, 4)).parts == 2);
    auto last = play(battle, a, 1);
    auto v = ok(last);
    CHECK(v.parts == 0 && v.train.health == 12 && v.enemy.poison == 4);
    CHECK(index(last, EventType::Health, 0) < index(last, EventType::Poison, 2));
    Battle restart;
    CHECK(ok(restart.start(s)).parts == 0);
}

void carryOver() {
    auto p = makeStarter(a.playerId, 1);
    p.unit.health = 6;
    p.deck.push_back(7);
    std::rotate(p.deck.begin(), p.deck.end() - 1, p.deck.end());
    const auto saved = p.deck;
    const int life = p.unit.health;
    content::bindAbilities(p, 1, {Relic::Armor});
    CHECK(p.deck == saved && p.unit.health == life);
    p.preset = saved; // Core validates the entire multiset, then deals the reward first.
    Battle next;
    const auto v = ok(next.start(setup({p})));
    CHECK(v.player.health == life && v.train.shield == 6);
    CHECK(v.hand.size() == 4 && v.drawCount + v.hand.size() == saved.size());
    for (std::size_t i = 0; i < v.hand.size(); ++i)
        CHECK(v.hand[i].card.definition == saved[i]);
}

void repairCapAndReset() {
    auto p = makeStarter(a.playerId, 1);
    hand(p, {4, 4, 4, 1});
    auto s = setup({p});
    s.train.health = 10;
    for (int left : {1, 2}) {
        Battle previous;
        auto first = s;
        first.enemy.health = 5;
        ok(previous.start(first));
        for (int i = 0; i < left; ++i) ok(play(previous, a, 4));
        const auto win = play(previous, a, 1);
        CHECK(win.result && win.result->outcome == Outcome::Victory);
        CHECK(ok(win).parts == left);
        Battle next;
        CHECK(ok(next.start(s)).parts == 0);
        for (int i = 1; i <= 2; ++i) CHECK(ok(play(next, a, 4)).parts == i);
        const auto last = play(next, a, 4);
        const auto v = ok(last);
        CHECK(v.train.health == 12 && v.parts == 0);
        CHECK(std::count_if(last.events.begin(), last.events.end(), [](const Event& e) {
            return e.type == EventType::Health && e.target == train && e.before == 10 && e.after == 12;
        }) == 1);
    }
}

void isolation() {
    auto s = setup({makeStarter(a.playerId, 1, {Relic::Amplifier}),
                    makeStarter(b.playerId, 2, {Relic::Amplifier})});
    for (auto& p : s.players) hand(p, {4, 5, 7, 3});
    Battle battle;
    ok(battle.start(s));
    CHECK(ok(play(battle, b, 4)).parts == 0);
    CHECK(battle.view(a)->parts == 0);
    CHECK(ok(play(battle, a, 4)).parts == 1);
    CHECK(ok(play(battle, b, 7)).enemy.poison == 4);
    CHECK(ok(play(battle, a, 5)).enemy.poison == 9);
    CHECK(battle.view(a)->parts == 1 && battle.view(b)->parts == 0);
}

void batteries() {
    for (int mask = 0; mask < 4; ++mask) {
        auto s = setup({makeStarter(a.playerId, 1, {Relic::Battery}),
                        makeStarter(b.playerId, 2, {Relic::Battery})});
        for (auto& p : s.players) hand(p, {3, 3, 3, 4});
        Battle battle;
        ok(battle.start(s));
        for (int i = 0; i < 2; ++i) {
            const auto who = i == 0 ? a : b;
            if (!(mask & (1 << i)))
                for (int j = 0; j < 3; ++j) ok(play(battle, who, 3));
            const auto v = ok(battle.endTurn(who));
            if (i == 0) CHECK(v.round == 1 && v.train.shield == 0);
        }
        const int expected = 3 * ((mask & 1) + ((mask >> 1) & 1));
        for (auto who : {a, b}) {
            const auto v = battle.view(who).value();
            CHECK(v.round == 2 && v.train.shield == expected && v.pendingTrainShield == 0);
            CHECK(v.energy == 3);
        }
        ok(battle.endTurn(a));
        CHECK(ok(battle.endTurn(b)).train.shield == 6);
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        const std::string name = argv[1];
        if (name == "binding") binding();
        else if (name == "catalyst") catalyst();
        else if (name == "catalyst_coop") catalystCoop();
        else if (name == "carry") carryOver();
        else if (name == "cap_reset") repairCapAndReset();
        else if (name == "repair") repair();
        else if (name == "isolation") isolation();
        else if (name == "batteries") batteries();
        else return 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
