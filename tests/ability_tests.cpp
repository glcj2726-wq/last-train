#include "content/abilities.h"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace content;
using namespace battle;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

namespace {
constexpr Actor player{Kind::Player, 7}, train{Kind::Train, 8}, enemy{Kind::Enemy, 9};
const Context initial{player, train, enemy, 0, 8, 12, 3};
const std::vector<Relic> all{Relic::Battery, Relic::Armor, Relic::Amplifier};

void single(const Plan& p, Change change, Actor target, int amount, std::optional<Relic> relic) {
    CHECK(p.requests.size() == 1);
    const auto& r = p.requests.front();
    CHECK(r.change == change && r.target == target && r.amount == amount && r.relic == relic);
}

void parts() {
    Loadout kit(Role::Engineer, all);
    Context s = initial;
    s.playedEffects = {{EffectType::Shield, Recipient::Train, 6}};
    Event played{1, EventType::Played, player, train, 0, 0, Card{4, 1}};
    for (int i = 1; i <= 2; ++i) {
        played.card->instance = i;
        const auto p = kit.onEvent(s, played);
        CHECK(p.nextParts == i && p.requests.empty());
        s.parts = p.nextParts;
    }
    played.card = Card{6, 3};
    s.playedEffects.push_back({EffectType::Damage, Recipient::SelectedEnemy, 6});
    played.target = enemy; // Compound card selects an enemy but also protects the train.
    auto p = kit.onEvent(s, played);
    CHECK(p.nextParts == 0);
    single(p, Change::Repair, train, 4, std::nullopt);
    s.durability = 11;
    single(kit.onEvent(s, played), Change::Repair, train, 1, std::nullopt);
    s.durability = 12;
    p = kit.onEvent(s, played);
    CHECK(p.requests.empty() && p.nextParts == 0);
    played.source.id++;
    CHECK(kit.onEvent(s, played).nextParts == 2);
    played.source = player;
    played.card = Card{3, 4};
    s.playedEffects = {{EffectType::Shield, Recipient::Self, 5}};
    CHECK(kit.onEvent(s, played).nextParts == 2);
    CHECK(kit.onEvent(s, Event{1, EventType::Started}).nextParts == 0);
}

void detonation() {
    Loadout kit(Role::Researcher, all);
    Unit target{enemy, 10, 4, 0};
    CHECK(!kit.catalyst(target));
    CHECK(catalystPreview(0) == 0 && catalystPreview(6) == 12);
    const int limit = (std::numeric_limits<int>::max)();
    CHECK(catalystPreview(limit) == limit);
    target.poison = 6;
    auto r = kit.catalyst(target);
    CHECK(r && r->change == Change::Detonate && r->target == enemy && r->amount == 2);
    CHECK(target.poison == 6 && target.shield == 4);
    CHECK(!Loadout(Role::Engineer, {}).catalyst(target));
    target.health = 0;
    CHECK(!kit.catalyst(target));
    const auto& def = catalog().definitions.at(catalystId);
    CHECK(def.cost == catalystCost && catalystCost == 1 && def.effects.size() == 1);
    const auto& effect = def.effects.front();
    CHECK(effect.type == EffectType::Detonate && effect.amount == r->amount);
    CHECK(effect.recipient == Recipient::SelectedEnemy);
    CHECK(catalog().names.at(catalystId) == catalystLabel().name);
}

void battleEvents(int hp) {
    Loadout kit(Role::Researcher, all);
    auto pilot = catalog().starter(Role::Researcher, player.id);
    pilot.preset = pilot.deck;
    auto& deck = *pilot.preset;
    std::iter_swap(deck.begin(), std::find(deck.begin(), deck.end(), 7));
    Battle b;
    auto open = b.start({42, {pilot}, {train, 8}, {enemy, hp}, catalog().definitions, {{train, 1}}, 1});
    CHECK(open.state);
    int armor = 0, poison = 0, battery = 0;
    auto consume = [&](const Reply& reply, Context s) {
        for (const auto& e : reply.events) {
            s.playedEffects = e.type == EventType::Played ? open.state->hand.front().effects : std::vector<Effect>{};
            const auto p = kit.onEvent(s, e);
            if (e.type == EventType::Started) {
                single(p, Change::TrainShield, train, 6, Relic::Armor);
                ++armor;
            } else if (e.type == EventType::Played) {
                single(p, Change::Poison, enemy, 1, Relic::Amplifier);
                ++poison;
            } else if (e.type == EventType::RoundEnded) {
                single(p, Change::ShieldAfterReset, train, 3, Relic::Battery);
                ++battery;
            } else CHECK(p.requests.empty());
        }
    };
    consume(open, initial);
    auto card = open.state->hand.front().card;
    CHECK(card.definition == 7);
    CHECK(b.play({42, 7}, card.instance, train).events.empty());
    auto turn = b.play({42, 7}, card.instance, enemy);
    CHECK(turn.state);
    Context snapshot = initial;
    snapshot.energy = turn.state->energy;
    consume(turn, snapshot);
    CHECK(armor == 1);
    if (hp == 6) {
        CHECK(turn.result && poison == 0 && battery == 0);
    } else {
        CHECK(snapshot.energy == 1 && poison == 1);
        consume(b.endTurn({42, 7}), snapshot);
        CHECK(battery == 1);
    }
}

void actualEffects() {
    Loadout kit(Role::Engineer, all);
    Context s = initial;
    const Effect protect{EffectType::Shield, Recipient::Train, 2};
    const Effect poison{EffectType::Poison, Recipient::SelectedEnemy, 1};
    Event played{1, EventType::Played, player, enemy, 0, 0, Card{1, 1}};
    // Upgraded shot and an unknown temporary card both get the actual effects.
    s.playedEffects = {protect, poison, protect, poison};
    for (Id id : {1u, 999u}) {
        played.card->definition = id;
        auto p = kit.onEvent(s, played);
        CHECK(p.nextParts == 1);
        single(p, Change::Poison, enemy, 1, Relic::Amplifier);
    }
    s.parts = 2;
    auto p = kit.onEvent(s, played);
    CHECK(p.nextParts == 0 && p.requests.size() == 2);
    CHECK(p.requests[0].change == Change::Repair && p.requests[1].change == Change::Poison);
    s.durability = 0;
    p = kit.onEvent(s, played);
    CHECK(p.nextParts == 2 && p.requests.empty());
    s.durability = 8;
    played.source.id++;
    p = kit.onEvent(s, played);
    CHECK(p.nextParts == 2 && p.requests.empty());
    played.source = player;
    played.type = EventType::Shield;
    p = kit.onEvent(s, played);
    CHECK(p.nextParts == 2 && p.requests.empty());
    played.type = EventType::Played;
    s.playedEffects.clear();
    for (Id id : {4u, 5u}) {
        played.card->definition = id;
        p = kit.onEvent(s, played);
        CHECK(p.nextParts == 2 && p.requests.empty());
    }
}

void boundaries() {
    Context s = initial;
    s.energy = 0;
    CHECK(Loadout(Role::Engineer, all).onEvent(s, Event{1, EventType::RoundEnded}).requests.empty());
    CHECK(Loadout(Role::Engineer, {}).onEvent(s, Event{1, EventType::Started}).requests.empty());
    try { Loadout duplicate(Role::Engineer, {Relic::Armor, Relic::Armor}); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Duplicate relic accepted");
}

void labels() {
    CHECK(rewardPool(Role::Engineer) == std::vector<Id>({1,2,3,4,5,6}));
    CHECK(rewardPool(Role::Researcher) == std::vector<Id>({1,2,3,4,5,7,8}));
    for (auto& entry : catalog().definitions) {
        auto ui = cardLabel(entry.first, entry.second.effects);
        CHECK(!ui.name.empty() && !ui.description.empty() && !ui.artId.empty());
    }
    for (auto r : all) CHECK(!relicLabel(r).description.empty());
    CHECK(cardLabel(catalystId, {}).name == catalystLabel().name);
    CHECK(roleLabel(Role::Engineer).name != roleLabel(Role::Researcher).name);
    auto preview = cardLabel(6, {{EffectType::Shield, Recipient::Train, 13}});
    CHECK(preview.description.find("13") != std::string::npos);
}
} // namespace

int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        const std::string test = argv[1];
        if (test == "parts") parts();
        else if (test == "detonation") detonation();
        else if (test == "equipment") battleEvents(28);
        else if (test == "finisher") battleEvents(6);
        else if (test == "boundaries") boundaries();
        else if (test == "actual_effects") actualEffects();
        else if (test == "labels") labels();
        else throw std::invalid_argument(test);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
