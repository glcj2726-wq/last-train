#include "core/battle.h"

#include <algorithm>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace battle;

// These checks run even when Release defines NDEBUG.
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

constexpr Actor player{Kind::Player, 7}, train{Kind::Train, 8}, enemy{Kind::Enemy, 9};
constexpr Action me{42, player.id};
enum : Id { Shot = 1, Cannon, Guard, Fortify, Gas };

Setup example() {
    const PlayerSetup pilot{
        {player, 14},
        {Shot, Shot, Cannon, Guard, Guard, Fortify, Fortify, Gas},
        std::vector<Id>{Shot, Guard, Fortify, Gas, Cannon, Shot, Guard, Fortify}};
    return {me.battleId, {pilot}, {train, 12}, {enemy, 28},
            {{Shot, {1, {{EffectType::Damage, Recipient::SelectedEnemy, 5}}}},
             {Cannon, {2, {{EffectType::Damage, Recipient::SelectedEnemy, 12}}}},
             {Guard, {1, {{EffectType::Shield, Recipient::Self, 5}}}},
             {Fortify, {1, {{EffectType::Shield, Recipient::Train, 6}}}},
             {Gas, {1, {{EffectType::Poison, Recipient::SelectedEnemy, 4}}}}},
            {{train, 10}, {player, 9}}, 314159};
}

View ok(const Reply& reply) {
    CHECK(reply.error == Error::None && reply.state && !reply.events.empty());
    for (std::size_t i = 1; i < reply.events.size(); ++i) {
        CHECK(reply.events[i].sequence > reply.events[i - 1].sequence);
        if (reply.state->players.size() == 1)
            CHECK(reply.events[i].sequence == reply.events[i - 1].sequence + 1);
    }
    CHECK((reply.state->phase == Phase::Finished) == reply.result.has_value());
    return *reply.state;
}

std::size_t count(const Reply& r, EventType type) {
    return std::count_if(r.events.begin(), r.events.end(),
                         [type](const Event& e) { return e.type == type; });
}

void denied(const Reply& reply, Error expected) {
    CHECK(reply.error == expected);
    CHECK(!reply.result && reply.events.empty() && !reply.state);
}

void checkAccepted(const Reply& r, Actor source, Card card, Actor selected = {}) {
    CHECK(count(r, EventType::PlayAccepted) == 1);
    const auto& e = r.events.front();
    CHECK(e.type == EventType::PlayAccepted && e.source == source && e.target == selected);
    CHECK(e.card && e.card->definition == card.definition && e.card->instance == card.instance);
}

void sameEffects(const std::vector<Effect>& actual, const std::vector<Effect>& expected) {
    CHECK(actual.size() == expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
        CHECK(actual[i].type == expected[i].type && actual[i].recipient == expected[i].recipient);
        CHECK(actual[i].amount == expected[i].amount);
    }
}

std::vector<Id> hand(const View& view) {
    std::vector<Id> ids;
    for (const auto& c : view.hand) ids.push_back(c.card.definition);
    return ids;
}

// Test-only observation and fault injection, independent of any enemy's rules.
struct IntentProbe {
    Intent answer;
    std::vector<IntentContext> calls{};
    int created = 0;
};

struct StubBehavior final : EnemyBehavior {
    IntentProbe& probe;
    explicit StubBehavior(IntentProbe& p) : probe(p) { ++probe.created; }
    Intent chooseIntent(const IntentContext& context) const override {
        probe.calls.push_back(context);
        return probe.answer;
    }
};

void behaviorScenario() {
    const Actor pilot{Kind::Player, 71}, car{Kind::Train, 82};
    const Action action{me.battleId, pilot.id};
    auto s = example();
    s.players.front().unit.actor = pilot;
    s.train.actor = car;
    s.intents.clear();
    IntentProbe probe{{car, 2}};
    s.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    Battle b;
    const auto start = b.start(s);
    const auto first = ok(start);
    CHECK(probe.created == 1 && probe.calls.size() == 1);
    const auto initial = probe.calls.front();
    CHECK(initial.round == 1 && initial.player.actor == pilot && initial.train.actor == car);
    CHECK(initial.enemy.actor == enemy && initial.enemy.health == 28);
    CHECK(first.intent && first.intent->target == car && first.intent->damage == 2);
    CHECK(count(start, EventType::Announced) == 1 && start.events.size() >= 3);
    const auto& announcement = start.events[start.events.size() - 2];
    CHECK(start.events[start.events.size() - 3].type == EventType::Drew);
    CHECK(announcement.type == EventType::Announced && announcement.source == enemy);
    CHECK(announcement.target == car && announcement.after == 2);
    CHECK(start.events.back().type == EventType::PhaseChanged);
    CHECK(start.events.back().after == static_cast<int>(Phase::Player));

    probe.answer = {pilot, 1};
    CHECK(b.view(action).value().intent.value().target == car);
    const auto gas = b.play(action, first.hand[3].card.instance, enemy);
    CHECK(ok(gas).intent.value().target == car && count(gas, EventType::Announced) == 0);
    CHECK(probe.calls.size() == 1);
    const auto turn = b.endTurn(action);
    const auto second = ok(turn);
    CHECK(probe.created == 1 && probe.calls.size() == 2 && probe.calls.back().round == 2);
    CHECK(probe.calls.back().train.health == 10 && probe.calls.back().enemy.health == 24);
    CHECK(probe.calls.back().enemy.poison == 3 && second.train.health == 10);
    CHECK(count(turn, EventType::Announced) == 1);
    CHECK(second.intent && second.intent->target == pilot && second.intent->damage == 1);
    probe.answer = {car, 0};
    const auto third = ok(b.endTurn(action));
    CHECK(third.player.health == 13 && third.train.health == 10);
    CHECK(third.intent && third.intent->target == car && third.intent->damage == 0);
    CHECK(probe.created == 1 && probe.calls.size() == 3);

    // Reusing the setup creates another instance. A poison kill skips the next choice.
    Battle other;
    s.enemy.health = 4;
    probe.answer = {car, 2};
    const auto opening = ok(other.start(s));
    CHECK(probe.created == 2 && probe.calls.size() == 4 && probe.calls.back().round == 1);
    ok(other.play(action, opening.hand[3].card.instance, enemy));
    const auto victory = other.endTurn(action);
    CHECK(ok(victory).train.health == 12 && victory.result && victory.result->outcome == Outcome::Victory);
    CHECK(count(victory, EventType::AttackCancelled) == 1);
    CHECK(count(victory, EventType::Announced) == 0 && probe.calls.size() == 4);
}

void scenario() {
    behaviorScenario();
    Battle b;
    const auto start = b.start(example());
    auto v = ok(start);
    CHECK(start.events.front().type == EventType::Started && start.events.front().sequence == 1);
    CHECK(count(start, EventType::Shuffled) == 0 && count(start, EventType::Drew) == 4);
    CHECK(v.round == 1 && v.version == 1 && v.phase == Phase::Player && !v.ended);
    CHECK(v.energy == 3 && v.drawCount == 4 && v.discardCount == 0);
    CHECK(hand(v) == std::vector<Id>({Shot, Guard, Fortify, Gas}));
    CHECK(v.intent && v.intent->target == train && v.intent->damage == 10);
    CHECK(v.hand[0].choices == std::vector<Actor>{enemy} && v.hand[1].choices.empty());
    sameEffects(v.hand[1].effects, {{EffectType::Shield, Recipient::Self, 5}});
    CHECK(v.hand[2].choices.empty());
    sameEffects(v.hand[2].effects, {{EffectType::Shield, Recipient::Train, 6}});
    sameEffects(v.hand[3].effects, {{EffectType::Poison, Recipient::SelectedEnemy, 4}});
    const auto first = b.play(me, v.hand[2].card.instance);
    checkAccepted(first, player, v.hand[2].card);
    CHECK(first.events.size() == 5 && first.events.back().target == train);
    CHECK(first.events.front().sequence == start.events.back().sequence + 1);
    CHECK(ok(first).train.shield == 6 && count(first, EventType::Played) == 1);
    ok(b.play(me, v.hand[3].card.instance, enemy));
    v = ok(b.play(me, v.hand[0].card.instance, enemy));
    CHECK(v.enemy.health == 23 && v.enemy.poison == 4 && v.energy == 0);
    CHECK(v.discardCount == 3 && v.train.shield == 6 && v.hand.size() == 1);

    const auto next = b.endTurn(me);
    v = ok(next);
    CHECK(v.version == 5 && v.round == 2 && v.energy == 3 && !v.ended);
    CHECK(v.enemy.health == 19 && v.enemy.poison == 3);
    CHECK(v.train.health == 8 && v.train.shield == 0 && v.player.health == 14);
    CHECK(v.drawCount == 0 && v.discardCount == 4 && count(next, EventType::RoundEnded) == 1);
    CHECK(hand(v) == std::vector<Id>({Cannon, Shot, Guard, Fortify}));
    CHECK(v.intent && v.intent->target == player && v.intent->damage == 9);
    std::vector<Id> changed;
    for (const auto& e : next.events) {
        if (e.type == EventType::Health) {
            changed.push_back(e.target.id);
            if (e.target == train) CHECK(e.before == 12 && e.after == 8 && e.source == enemy);
        }
    }
    CHECK(changed == std::vector<Id>({enemy.id, train.id}));
    ok(b.play(me, v.hand[0].card.instance, enemy));
    v = ok(b.play(me, v.hand[1].card.instance, enemy));
    CHECK(v.energy == 0 && v.enemy.health == 2);
    const auto last = b.endTurn(me);
    v = ok(last);
    CHECK(last.result && last.result->outcome == Outcome::Victory);
    CHECK(last.result->playerHealth == 14 && last.result->durability == 8);
    CHECK(!v.intent && v.enemy.health == 0 && v.round == 2);
    CHECK(count(last, EventType::AttackCancelled) == 1);
    CHECK(count(last, EventType::PlayAccepted) == 0);
    CHECK(count(last, EventType::RoundEnded) == 0 && count(last, EventType::Health) == 1);
    CHECK(last.events.back().type == EventType::Finished);
    denied(b.endTurn(me), Error::Finished);
    denied(b.play(me, 1, enemy), Error::Finished);
    CHECK(b.view(me)->version == v.version);
}

void setup() {
    Battle b;
    CHECK(!b.view(me));
    denied(b.play(me, 1, enemy), Error::NotStarted);
    denied(b.endTurn(me), Error::NotStarted);
    auto s = example();
    s.players.front().preset->pop_back();
    denied(b.start(s), Error::InvalidPreset);
    s.players.front().preset->push_back(Gas);
    denied(b.start(s), Error::InvalidPreset);
    s = example();
    s.intents.front().target = enemy;
    denied(b.start(s), Error::InvalidSetup);
    s = example();
    s.definitions.at(Shot).effects.push_back({EffectType::Damage, Recipient::Self, 1});
    denied(b.start(s), Error::InvalidSetup);
    s = example();
    s.definitions.erase(Guard);
    denied(b.start(s), Error::InvalidSetup);
    s = example();
    s.intents.back().damage = -1;
    denied(b.start(s), Error::InvalidSetup);
    s.intents.clear();
    denied(b.start(s), Error::InvalidSetup);
    s.makeEnemyBehavior = [] { return std::unique_ptr<EnemyBehavior>{}; };
    denied(b.start(s), Error::InvalidSetup);
    IntentProbe probe{{train, 0}};
    s.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    s.intents = {{train, 1}};
    denied(b.start(s), Error::InvalidSetup);
    CHECK(probe.created == 0);
    CHECK(!b.view(me));
    const auto start = b.start(example());
    CHECK(ok(start).version == 1 && start.events.front().sequence == 1);
    denied(b.start(example()), Error::AlreadyStarted);
}

void instances() {
    auto s = example();
    s.players.front().preset = s.players.front().deck;
    Battle b;
    const auto v = ok(b.start(s));
    const auto first = v.hand[0].card;
    const auto second = v.hand[1].card;
    CHECK(first.definition == second.definition && first.instance != second.instance);
    const auto r = b.play(me, second.instance, enemy);
    const auto now = ok(r);
    checkAccepted(r, player, second, enemy);
    CHECK(now.energy == 2 && now.enemy.health == 23 && now.discardCount == 1);
    CHECK(now.hand.size() == 3 && now.hand.front().card.instance == first.instance);
    CHECK(count(r, EventType::Played) == 1 && count(r, EventType::Energy) == 1);
    for (const auto& event : r.events) CHECK(event.card && event.card->instance == second.instance);
    denied(b.play(me, second.instance, enemy), Error::NotInHand);
}

void sameState(const View& a, const View& b) {
    CHECK(a.roleId == b.roleId && a.relicIds == b.relicIds);
    CHECK(a.parts == b.parts && a.pendingTrainShield == b.pendingTrainShield);
    CHECK(a.maxTrainDurability == b.maxTrainDurability);
    CHECK(a.battleId == b.battleId && a.round == b.round && a.version == b.version);
    CHECK(a.phase == b.phase && a.energy == b.energy && a.ended == b.ended);
    CHECK(a.drawCount == b.drawCount && a.discardCount == b.discardCount);
    CHECK(a.intent.has_value() == b.intent.has_value());
    if (a.intent) CHECK(a.intent->target == b.intent->target && a.intent->damage == b.intent->damage);
    const auto sameUnit = [](const Unit& x, const Unit& y) {
        return x.actor == y.actor && x.health == y.health && x.shield == y.shield && x.poison == y.poison;
    };
    CHECK(sameUnit(a.player, b.player) && sameUnit(a.enemy, b.enemy) && sameUnit(a.train, b.train));
    CHECK(a.players.size() == b.players.size());
    for (std::size_t i = 0; i < a.players.size(); ++i) {
        const auto& x = a.players[i];
        const auto& y = b.players[i];
        CHECK(sameUnit(x.unit, y.unit) && x.roleId == y.roleId && x.energy == y.energy);
        CHECK(x.ended == y.ended && x.handCount == y.handCount);
    }
    CHECK(hand(a) == hand(b));
    for (std::size_t i = 0; i < a.hand.size(); ++i) {
        CHECK(a.hand[i].card.instance == b.hand[i].card.instance);
        CHECK(a.hand[i].cost == b.hand[i].cost && a.hand[i].choices == b.hand[i].choices);
        sameEffects(a.hand[i].effects, b.hand[i].effects);
    }
}

struct InactiveAbility final : PlayerAbility {
    int& live;
    explicit InactiveAbility(int& count) : live(count) { ++live; }
    ~InactiveAbility() override { --live; }
    AbilityPlan onEvent(const AbilityContext& c, const Event&) const override {
        return {c.parts, {}};
    }
};

void abilityState() {
    int live = 0;
    Battle b;
    auto s = example();
    s.train.health = 8;
    auto& pilot = s.players.front();
    for (int limit : {-1, 0, 7}) {
        s.maxTrainDurability = limit;
        denied(b.start(s), Error::InvalidSetup);
    }
    s.maxTrainDurability = 12;
    pilot.roleId = 0;
    denied(b.start(s), Error::InvalidSetup);
    pilot.roleId = 41;
    pilot.relicIds = {3, 0};
    denied(b.start(s), Error::InvalidSetup);
    pilot.relicIds = {3, 1, 3};
    denied(b.start(s), Error::InvalidSetup);
    pilot.relicIds = {3, 1, 2};
    pilot.makePlayerAbility = [] { return std::unique_ptr<PlayerAbility>{}; };
    denied(b.start(s), Error::InvalidSetup);
    CHECK(!b.view(me));

    pilot.makePlayerAbility = [&] { return std::make_unique<InactiveAbility>(live); };
    const auto opening = b.start(s);
    const auto first = ok(opening);
    CHECK(first.version == 1 && opening.events.front().sequence == 1 && live == 1);
    CHECK(first.roleId == 41 && first.relicIds == pilot.relicIds);
    CHECK(first.train.health == 8 && first.maxTrainDurability == 12);
    CHECK(first.parts == 0 && first.pendingTrainShield == 0);
    {
        Battle other;
        sameState(first, ok(other.start(s)));
        CHECK(live == 2);
        ok(other.play(me, first.hand[2].card.instance));
        const auto next = ok(other.endTurn(me));
        CHECK(next.train.health == 4 && next.maxTrainDurability == 12);
        CHECK(next.parts == 0 && next.pendingTrainShield == 0);
        sameState(first, b.view(me).value());
    }
    CHECK(live == 1);
    pilot.roleId.reset();
    pilot.relicIds.clear();
    s.maxTrainDurability = 8;
    auto copy = b.view(me).value();
    copy.roleId = 99;
    copy.relicIds.clear();
    copy.parts = copy.pendingTrainShield = copy.maxTrainDurability = 99;
    sameState(first, b.view(me).value());
}

void roster() {
    abilityState();
    Battle b;
    auto s = example();
    s.players.clear();
    denied(b.start(s), Error::InvalidSetup);

    s = example();
    const PlayerSetup second{{{Kind::Player, 55}, 10}, {Guard}, std::nullopt};
    s.players.push_back(second);
    s.players.push_back({{{Kind::Player, 56}, 10}, {Guard}, std::nullopt});
    denied(b.start(s), Error::InvalidSetup);
    s.players.pop_back();
    s.players.back() = s.players.front();
    denied(b.start(s), Error::InvalidSetup);

    s = example();
    s.players.front().deck.clear();
    s.players.front().preset.reset();
    denied(b.start(s), Error::InvalidSetup);
    CHECK(!b.view(me));
    const auto start = b.start(example());
    CHECK(ok(start).version == 1 && start.events.front().sequence == 1);
    CHECK(!start.state->roleId && start.state->relicIds.empty());
    CHECK(start.state->parts == 0 && start.state->pendingTrainShield == 0);
    CHECK(start.state->maxTrainDurability == start.state->train.health);
}

void playerId() {
    auto s = example();
    const Actor pilot{Kind::Player, 70001};
    const Action action{s.battleId, pilot.id};
    s.players = {{{pilot, 21}, {Shot, Guard, Fortify, Gas, Cannon},
                  std::vector<Id>{Fortify, Guard, Shot, Gas, Cannon}}};
    s.intents = {{pilot, 8}, {train, 9}};
    Battle b;
    const auto start = b.start(s);
    const auto first = ok(start);
    CHECK(first.player.actor == pilot && first.player.health == 21);
    CHECK(first.train.actor == train && first.train.health == 12);
    CHECK(first.drawCount == 1 && first.energy == 3);
    CHECK(hand(first) == std::vector<Id>({Fortify, Guard, Shot, Gas}));
    CHECK(first.intent && first.intent->target == pilot);
    for (const auto& e : start.events) {
        if (e.type == EventType::Drew || e.type == EventType::Energy) CHECK(e.target == pilot);
    }

    // Once started, the battle owns its state independently of the caller.
    s.players.clear();
    s.train.health = 1;
    sameState(first, b.view(action).value());
    const auto fortify = b.play(action, first.hand[0].card.instance);
    const auto shielded = ok(fortify);
    CHECK(shielded.energy == 2 && shielded.hand.size() == 3 && shielded.discardCount == 1);
    CHECK(shielded.train.shield == 6 && shielded.player.shield == 0);
    checkAccepted(fortify, pilot, first.hand[0].card);
    CHECK(fortify.events.size() == 5);
    CHECK(fortify.events[1].type == EventType::Energy && fortify.events[1].target == pilot);
    CHECK(fortify.events[2].type == EventType::Discarded && fortify.events[2].source == pilot);
    CHECK(fortify.events[3].type == EventType::Shield && fortify.events[3].target == train);
    CHECK(fortify.events[4].type == EventType::Played && fortify.events[4].source == pilot);

    const auto guard = ok(b.play(action, first.hand[1].card.instance));
    CHECK(guard.player.shield == 5 && guard.train.shield == 6 && guard.energy == 1);
    const auto next = ok(b.endTurn(action));
    CHECK(next.player.actor == pilot && next.player.health == 18 && next.player.shield == 0);
    CHECK(next.train.health == 12 && next.train.shield == 0);
    CHECK(next.round == 2 && next.energy == 3 && next.hand.size() == 4);
    CHECK(next.hand.front().card.definition == Cannon && next.drawCount == 1);
    const auto third = ok(b.endTurn(action));
    CHECK(third.train.health == 3 && third.player.health == 18);
}

void invalidPlayer() {
    Battle b;
    auto s = example();
    s.intents = {{train, 1}};  // Invalid identity must fail even without a player-targeted intent.
    s.players.front().unit.actor.id = 0;
    denied(b.start(s), Error::InvalidSetup);
    s.players.front().unit.actor = enemy;
    denied(b.start(s), Error::InvalidSetup);
    s.players.front().unit.actor = player;
    s.intents = {{{Kind::Player, 99}, 8}};
    denied(b.start(s), Error::InvalidSetup);

    const auto start = b.start(example());
    const auto before = ok(start);
    const auto shot = before.hand.front().card.instance;
    for (Id id : {Id{0}, Id{1}, train.id, enemy.id, Id{70001}}) {
        const Action invalid{me.battleId, id};
        CHECK(!b.view(invalid));
        denied(b.play(invalid, shot, enemy), Error::WrongPlayer);
        denied(b.endTurn(invalid), Error::WrongPlayer);
        CHECK(!b.view(invalid));
        sameState(before, b.view(me).value());
    }
    const auto accepted = b.play(me, shot, enemy);
    CHECK(ok(accepted).version == before.version + 1);
    CHECK(accepted.events.front().sequence == start.events.back().sequence + 1);
}

void sameStep(const Reply& left, const Reply& right) {
    sameState(ok(left), ok(right));
    CHECK(left.events.size() == right.events.size());
    for (std::size_t j = 0; j < left.events.size(); ++j) {
        const auto& x = left.events[j];
        const auto& y = right.events[j];
        CHECK(x.sequence == y.sequence && x.type == y.type);
        CHECK(x.source == y.source && x.target == y.target && x.before == y.before && x.after == y.after);
        CHECK(x.relicId == y.relicId);
        CHECK(x.card.has_value() == y.card.has_value());
        if (x.card) CHECK(x.card->instance == y.card->instance && x.card->definition == y.card->definition);
    }
}

void intentRollback(bool withAbility) {
    int live = 0;
    auto fixed = example();
    fixed.players.front().deck = {Shot, Guard, Fortify, Gas};
    fixed.players.front().preset.reset();  // Shuffle on start and every subsequent round.
    fixed.intents = {{train, 1}};
    if (withAbility) {
        fixed.maxTrainDurability = 18;
        fixed.players.front().roleId = 42;
        fixed.players.front().relicIds = {2, 1};
    }
    auto dynamic = fixed;
    if (withAbility) {
        dynamic.players.front().makePlayerAbility = [&] {
            return std::make_unique<InactiveAbility>(live);
        };
    }
    dynamic.intents.clear();
    IntentProbe probe{{train, 1}};
    dynamic.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    Battle b, control;
    const std::vector<Intent> invalid{
        {enemy, 0}, {{Kind::Player, 999}, 1}, {{Kind::Train, player.id}, 2}, {train, -1}};
    for (const auto& intent : invalid) {
        probe.answer = intent;
        denied(b.start(dynamic), Error::InvalidIntent);
        CHECK(!b.view(me) && live == 0);
    }
    probe.answer = fixed.intents.front();
    const auto start = b.start(dynamic);
    sameStep(start, control.start(fixed));
    CHECK(start.events.front().sequence == 1 && start.state->version == 1);
    const auto& cards = start.state->hand;
    const auto gas = std::find_if(cards.begin(), cards.end(), [](const CardView& c) {
        return c.card.definition == Gas;
    });
    CHECK(gas != cards.end());
    sameStep(b.play(me, gas->card.instance, enemy), control.play(me, gas->card.instance, enemy));
    const auto before = b.view(me).value();
    for (const auto& intent : invalid) {
        probe.answer = intent;
        denied(b.endTurn(me), Error::InvalidIntent);
        sameState(before, b.view(me).value());
        CHECK(probe.calls.back().round == 2 && probe.calls.back().train.health == 11);
        CHECK(probe.calls.back().enemy.health == 24 && probe.calls.back().enemy.poison == 3);
    }
    probe.answer = fixed.intents.front();
    for (int i = 0; i < 5; ++i) {
        const auto retry = b.endTurn(me);
        sameStep(retry, control.endTurn(me));
        CHECK(count(retry, EventType::Shuffled) == 1);
        CHECK(live == (withAbility ? 1 : 0));
    }
}

void rejection() {
    intentRollback(false);
    intentRollback(true);
    Battle b;
    Battle control;
    auto s = example();
    s.intents = {{train, 0}};
    auto v = ok(b.start(s));
    ok(control.start(s));
    const Id shot = v.hand[0].card.instance;
    CHECK(!b.view({43, player.id}) && !b.view({42, 88}));
    denied(b.play({43, player.id}, shot, enemy), Error::WrongBattle);
    denied(b.endTurn({42, 88}), Error::WrongPlayer);
    denied(b.play({42, 88}, shot, enemy), Error::WrongPlayer);
    denied(b.play(me, shot), Error::InvalidTarget);
    denied(b.play(me, shot, train), Error::InvalidTarget);
    denied(b.play(me, shot, Actor{Kind::Enemy, 100}), Error::InvalidTarget);
    denied(b.play(me, v.hand[2].card.instance, enemy), Error::InvalidTarget);
    sameState(v, b.view(me).value());
    for (int index : {0, 1, 2}) {
        const auto target = index == 0 ? std::optional<Actor>(enemy) : std::nullopt;
        ok(b.play(me, v.hand[index].card.instance, target));
        ok(control.play(me, v.hand[index].card.instance, target));
    }
    denied(b.play(me, shot, enemy), Error::NotInHand);
    denied(b.play(me, v.hand[3].card.instance, enemy), Error::InsufficientEnergy);
    sameState(control.view(me).value(), b.view(me).value());
    for (int i = 0; i < 6; ++i) {
        const auto actual = b.endTurn(me);
        const auto expected = control.endTurn(me);
        sameState(ok(expected), ok(actual));
        CHECK(actual.events.back().sequence == expected.events.back().sequence);
    }
}

void piles() {
    auto s = example();
    s.intents = {{player, 0}};
    s.players.front().deck.push_back(Gas);
    s.players.front().preset->push_back(Gas);
    Battle b;
    const auto first = ok(b.start(s));
    const auto second = ok(b.endTurn(me));
    CHECK(second.drawCount == 1 && second.discardCount == 4);
    const auto round = b.endTurn(me);
    const auto third = ok(round);
    CHECK(third.drawCount == 5 && third.discardCount == 0 && third.hand.size() == 4);
    CHECK(third.hand.front().card.definition == Gas && count(round, EventType::Shuffled) == 1);
    std::vector<EventType> order;
    for (const auto& event : round.events) {
        if (event.type == EventType::Drew || event.type == EventType::Shuffled) order.push_back(event.type);
    }
    CHECK(order == std::vector<EventType>({EventType::Drew, EventType::Shuffled, EventType::Drew,
                                          EventType::Drew, EventType::Drew}));
    std::map<Id, Id> instances;
    for (const auto& v : {first, second}) {
        for (const auto& c : v.hand) instances.emplace(c.card.instance, c.card.definition);
    }
    CHECK(instances.size() == 8 && !instances.count(third.hand[0].card.instance));
    for (std::size_t i = 1; i < third.hand.size(); ++i) {
        const auto c = third.hand[i].card;
        CHECK(instances.at(c.instance) == c.definition);
        instances.erase(c.instance);
    }

    Battle shortDeck;
    s.players.front().deck = {Guard};
    s.players.front().preset = s.players.front().deck;
    const auto single = ok(shortDeck.start(s));
    CHECK(single.hand.size() == 1 && single.drawCount == 0 && single.discardCount == 0);
    const auto again = ok(shortDeck.endTurn(me));
    CHECK(again.hand.size() == 1 && again.hand[0].card.instance == single.hand[0].card.instance);
}

void shields() {
    auto s = example();
    s.players.front().unit.shield = 2;
    s.train.shield = 12;
    s.enemy.shield = 7;
    Battle b;
    auto v = ok(b.start(s));
    CHECK(v.player.shield == 2 && v.train.shield == 12 && v.enemy.shield == 7);
    sameEffects(v.hand[0].effects, {{EffectType::Damage, Recipient::SelectedEnemy, 5}});
    v = ok(b.play(me, v.hand[0].card.instance, enemy));
    CHECK(v.enemy.health == 28 && v.enemy.shield == 2);
    v = ok(b.play(me, v.hand[0].card.instance));
    CHECK(v.player.shield == 7 && v.train.shield == 12);
    v = ok(b.play(me, v.hand.back().card.instance, enemy));
    CHECK(v.enemy.poison == 4);
    v = ok(b.endTurn(me));
    CHECK(v.enemy.health == 24 && v.enemy.shield == 0 && v.enemy.poison == 3);
    CHECK(v.player.shield == 0 && v.train.shield == 0 && v.train.health == 12);
    ok(b.play(me, v.hand[2].card.instance));
    v = ok(b.endTurn(me));
    CHECK(v.player.health == 10 && v.player.shield == 0 && v.enemy.poison == 2);

    Battle stacking;
    s.players.front().deck = {Gas, Gas};
    s.players.front().preset = s.players.front().deck;
    v = ok(stacking.start(s));
    ok(stacking.play(me, v.hand[0].card.instance, enemy));
    CHECK(ok(stacking.play(me, v.hand[1].card.instance, enemy)).enemy.poison == 8);
    v = ok(stacking.endTurn(me));
    CHECK(v.enemy.health == 20 && v.enemy.poison == 7);
}

void lethal() {
    for (Actor victim : {train, player}) {
        auto s = example();
        s.train.health = 8;
        s.train.shield = 6;
        s.intents = {{victim, 14}};
        Battle b;
        ok(b.start(s));
        const auto r = b.endTurn(me);
        const auto v = ok(r);
        CHECK(r.result && r.result->battleId == me.battleId);
        CHECK(r.result->outcome == (victim == train ? Outcome::TrainLost : Outcome::PlayerLost));
        CHECK(r.result->durability == (victim == train ? 0 : 8));
        CHECK(r.result->playerHealth == (victim == player ? 0 : 14));
        CHECK(v.phase == Phase::Finished && !v.intent && count(r, EventType::RoundEnded) == 0);
        denied(b.play(me, 1, enemy), Error::Finished);
        denied(b.endTurn(me), Error::Finished);
        sameState(v, b.view(me).value());
    }
    // A synthetic combination checks effect ordering without adding a sixth card.
    auto s = example();
    s.definitions.at(Shot).effects.push_back({EffectType::Shield, Recipient::Train, 6});
    for (int health : {5, 6}) {
        s.enemy.health = health;
        Battle b;
        const auto start = b.start(s);
        const auto v = ok(start);
        const auto& combo = v.hand.front();
        const auto id = combo.card.instance;
        CHECK(combo.cost == 1 && combo.choices == std::vector<Actor>{enemy});
        sameEffects(combo.effects, {{EffectType::Damage, Recipient::SelectedEnemy, 5},
                                    {EffectType::Shield, Recipient::Train, 6}});
        auto copy = b.view(me).value();
        sameState(v, copy);
        copy.hand.front().effects.front().amount = 99;
        copy.hand.front().effects.pop_back();
        sameState(v, b.view(me).value());
        denied(b.play(me, id, train), Error::InvalidTarget);
        sameState(v, b.view(me).value());
        const auto r = b.play(me, id, enemy);
        const auto next = ok(r);
        checkAccepted(r, player, combo.card, enemy);
        CHECK(r.events.front().sequence == start.events.back().sequence + 1);
        CHECK(r.events.size() == 6);
        CHECK(r.events[1].type == EventType::Energy && r.events[2].type == EventType::Discarded);
        CHECK(r.events[3].type == EventType::Health && r.events[3].target == enemy);
        CHECK(next.version == v.version + 1 && next.energy == v.energy - 1);
        CHECK(next.enemy.health == health - 5);
        CHECK(next.train.shield == (health == 5 ? 0 : 6));
        CHECK(count(r, EventType::Played) == (health == 5 ? 0u : 1u));
        if (health == 5) {
            CHECK(r.events[4].type == EventType::PhaseChanged && r.events[5].type == EventType::Finished);
            CHECK(r.result && r.result->outcome == Outcome::Victory);
        } else {
            CHECK(r.events[4].type == EventType::Shield && r.events[4].target == train);
            CHECK(r.events[5].type == EventType::Played && r.events[5].target == enemy);
        }
    }
}

void replay() {
    auto s = example();
    s.players.front().preset.reset();
    s.intents = {{train, 0}};
    Battle a, b;
    auto left = a.start(s);
    auto right = b.start(s);
    CHECK(count(left, EventType::Shuffled) == 1);
    std::vector<Id> opening;
    for (const auto& c : ok(left).hand) opening.push_back(c.card.instance);
    bool differs = false;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        Battle other;
        s.seed = seed;
        std::vector<Id> order;
        for (const auto& c : ok(other.start(s)).hand) order.push_back(c.card.instance);
        if (order != opening) differs = true;
    }
    CHECK(differs);
    for (int i = 0; i < 12; ++i) {
        sameStep(left, right);
        auto copy = a.view(me).value();
        copy.hand.clear();
        sameState(a.view(me).value(), b.view(me).value());
        left = a.endTurn(me);
        right = b.endTurn(me);
    }
}

constexpr Actor mate{Kind::Player, 3};
constexpr Action other{me.battleId, mate.id};

Setup duo() {
    auto s = example();
    s.players.front().roleId = 1;
    s.players.push_back({{mate, 10}, {Cannon, Guard, Shot, Gas},
                         std::vector<Id>{Cannon, Guard, Shot, Gas}, 2});
    s.intents = {{mate, 6}, {train, 4}};
    return s;
}

// Runnable B06 example: the higher ID was configured first.
void coop() {
    Battle b;
    const auto start = b.start(duo());
    const auto a = ok(start);
    const auto partner = b.replyFor(other, a.version).value();
    const auto p = ok(partner);
    CHECK(a.players.size() == 2 && a.players[0].unit.actor == player);
    CHECK(a.players[1].unit.actor == mate && a.players[1].roleId == 2);
    CHECK(p.player.actor == mate && p.roleId == 2 && p.players[0].roleId == 1);
    CHECK(a.drawCount == 4 && p.drawCount == 0 && a.energy == 3 && p.energy == 3);
    CHECK(hand(a) == std::vector<Id>({Shot, Guard, Fortify, Gas}));
    CHECK(hand(p) == std::vector<Id>({Cannon, Guard, Shot, Gas}));
    for (const Reply* r : {&start, &partner}) {
        CHECK(count(*r, EventType::Announced) == 1 && count(*r, EventType::Drew) == 4);
        for (const auto& e : r->events) {
            if (e.card) CHECK(e.type == EventType::Drew && e.target == r->state->player.actor);
        }
    }
    CHECK(start.events.back().sequence == partner.events.back().sequence);
    const auto waiting = b.endTurn(me);
    CHECK(waiting.events.size() == 1 && waiting.events.front().type == EventType::Ended);
    CHECK(ok(waiting).ended && waiting.state->hand.size() == 4 && !waiting.state->discardCount);
    CHECK(waiting.state->hand.front().choices.empty());
    denied(b.endTurn(me), Error::WrongPhase);
    denied(b.play(me, a.hand.front().card.instance, enemy), Error::WrongPhase);
    sameState(*waiting.state, b.view(me).value());
    const auto guard = ok(b.play(other, p.hand[1].card.instance));
    CHECK(guard.player.shield == 5 && guard.energy == 2 && guard.players[0].ended);
    const auto spectator = b.view(me).value();
    CHECK(spectator.energy == 3 && spectator.players[1].energy == 2);
    CHECK(spectator.players[1].handCount == 3 && spectator.players[1].unit.shield == 5);
    const auto end = b.endTurn(other);
    const auto next = ok(end);
    CHECK(next.round == 2 && next.player.health == 9 && next.player.shield == 0);
    CHECK(next.intent->target == train && count(end, EventType::Announced) == 1);
    CHECK(count(end, EventType::Health) == 1 && count(end, EventType::RoundEnded) == 1);
    const auto first = b.replyFor(me, next.version).value();
    CHECK(count(first, EventType::Discarded) == 4 && count(end, EventType::Discarded) == 3);
    CHECK(!count(first, EventType::Shuffled) && count(end, EventType::Shuffled) == 1);
    for (const Reply* r : {&first, &end}) {
        CHECK(ok(*r).energy == 3 && !r->state->ended && r->state->hand.size() == 4);
        CHECK(count(*r, EventType::Drew) == 4);
        for (const auto& e : r->events)
            if (e.card) CHECK(e.target == r->state->player.actor && e.card->instance);
    }
}

void coopPrivacy() {
    Battle b;
    auto s = duo();
    s.enemy.health = 17;
    const auto a = ok(b.start(s));
    const auto p = b.view(other).value();
    const auto shot = a.hand[0].card;
    const auto cannon = p.hand[0].card;
    CHECK(!b.replyFor({43, mate.id}, a.version) && !b.replyFor({42, 88}, a.version));
    denied(b.play({43, mate.id}, cannon.instance, enemy), Error::WrongBattle);
    denied(b.endTurn({42, 88}), Error::WrongPlayer);
    denied(b.play(me, cannon.instance, enemy), Error::NotInHand);
    denied(b.play(other, shot.instance, enemy), Error::NotInHand);
    denied(b.play(other, cannon.instance, mate), Error::InvalidTarget);
    sameState(a, b.view(me).value());
    sameState(p, b.view(other).value());
    const auto hit = b.play(me, shot.instance, enemy);
    checkAccepted(hit, player, shot, enemy);
    CHECK(!b.replyFor(other, a.version));
    auto visible = b.replyFor(other, hit.state->version).value();
    checkAccepted(visible, player, {Shot, 0}, enemy);
    CHECK(count(visible, EventType::Played) == 1 && !count(visible, EventType::Discarded));
    for (const auto& e : visible.events) if (e.card) CHECK(!e.card->instance);
    visible.state->hand.clear();
    visible.events.clear();
    CHECK(b.view(other)->hand.size() == 4 && !b.replyFor(other, hit.state->version)->events.empty());
    ok(b.play(other, p.hand[1].card.instance));
    ok(b.play(me, a.hand[2].card.instance));
    const auto win = b.play(other, cannon.instance, enemy);
    checkAccepted(win, mate, cannon, enemy);
    const auto team = b.replyFor(me, win.state->version).value();
    checkAccepted(team, mate, {Cannon, 0}, enemy);
    CHECK(!count(team, EventType::Played) && count(team, EventType::Finished) == 1);
    for (const auto& e : team.events) if (e.card) CHECK(!e.card->instance);
    CHECK(team.result && win.result && team.result->outcome == Outcome::Victory);
    CHECK(team.result->healthByPlayer == win.result->healthByPlayer);
    denied(b.endTurn(me), Error::Finished);

    Battle limited;
    const auto original = ok(limited.start(duo()));
    ok(limited.play(other, cannon.instance, enemy));
    const auto spent = ok(limited.play(other, p.hand[1].card.instance));
    CHECK(!spent.energy && spent.players[0].energy == original.energy);
    const auto teammate = limited.view(me).value();
    denied(limited.play(other, p.hand[2].card.instance, enemy), Error::InsufficientEnergy);
    sameState(spent, limited.view(other).value());
    sameState(teammate, limited.view(me).value());
}

void coopOutcomes() {
    for (Actor target : {player, mate, train}) {
        auto s = duo();
        s.intents = {{target, 50}};
        Battle b;
        ok(b.start(s));
        ok(b.endTurn(other));
        const auto r = b.endTurn(me);
        const auto result = r.result.value();
        CHECK(result.outcome == (target == train ? Outcome::TrainLost : Outcome::PlayerLost));
        CHECK(result.healthByPlayer.at(player.id) == (target == player ? 0 : 14));
        CHECK(result.healthByPlayer.at(mate.id) == (target == mate ? 0 : 10));
        CHECK(result.durability == (target == train ? 0 : 12));
        const auto peer = b.replyFor(other, r.state->version).value();
        CHECK(peer.result->healthByPlayer == result.healthByPlayer && peer.result->outcome == result.outcome);
        denied(b.endTurn(other), Error::Finished);
    }
    Battle b;
    auto s = duo();
    s.enemy.health = 4;
    const auto v = ok(b.start(s));
    ok(b.play(me, v.hand.back().card.instance, enemy));
    ok(b.endTurn(me));
    const auto r = b.endTurn(other);
    CHECK(r.result->outcome == Outcome::Victory && count(r, EventType::AttackCancelled) == 1);
    CHECK(r.result->healthByPlayer.at(mate.id) == 10);
}

void coopRollback() {
    auto s = duo();
    Battle b, control;
    s.players.back().preset->pop_back();
    denied(b.start(s), Error::InvalidPreset);
    s = duo();
    s.players.back().deck.clear();
    denied(b.start(s), Error::InvalidSetup);
    s = duo();
    s.intents = {{{Kind::Player, 77}, 1}};
    denied(b.start(s), Error::InvalidSetup);
    for (auto& config : s.players) {
        config.preset.reset();
        config.deck.resize(4);
    }
    IntentProbe probe{{mate, 1}};
    s.intents.clear();
    s.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    ok(b.start(s));
    CHECK(probe.calls.size() == 1 && probe.calls[0].player.actor == player);
    CHECK(probe.calls[0].players.size() == 2 && probe.calls[0].players[1].actor == mate);
    const auto waiting = b.endTurn(other);
    const auto before = b.view(me).value();
    CHECK(probe.calls.size() == 1);
    probe.answer = {{Kind::Enemy, mate.id}, 1};
    denied(b.endTurn(me), Error::InvalidIntent);
    sameState(before, b.view(me).value());
    sameStep(waiting, b.replyFor(other, before.version).value());
    probe.answer = {mate, 1};
    ok(control.start(s));
    ok(control.endTurn(other));
    const auto retry = b.endTurn(me);
    sameStep(retry, control.endTurn(me));
    sameStep(b.replyFor(other, retry.state->version).value(),
             control.replyFor(other, retry.state->version).value());
}

using Change = AbilityChange;
using Hook = std::function<AbilityPlan(const AbilityContext&, const Event&)>;

struct TestAbility final : PlayerAbility {
    Hook hook;
    explicit TestAbility(Hook fn) : hook(std::move(fn)) {}
    AbilityPlan onEvent(const AbilityContext& c, const Event& e) const override {
        return hook(c, e);
    }
};

void attach(PlayerSetup& p, Hook hook) {
    p.relicIds = {92, 11};
    p.makePlayerAbility = [hook] { return std::make_unique<TestAbility>(hook); };
}

// Synthetic definitions: the core never looks up a content card ID or a role.
constexpr Id primer = 811, trigger = 907;

struct CatalystStub final : PlayerAbility {
    using Query = std::function<std::optional<AbilityRequest>(const Unit&)>;
    Query query;
    Hook observe;
    CatalystStub(Query q, Hook h) : query(std::move(q)), observe(std::move(h)) {}

    std::optional<AbilityRequest> catalyst(const Unit& target) const override {
        return query(target);
    }
    AbilityPlan onEvent(const AbilityContext& c, const Event& event) const override {
        return observe ? observe(c, event) : AbilityPlan{c.parts, {}};
    }
};

AbilityRequest detonate(const Unit& target) {
    return {Change::Detonate, target.actor, 2};
}

Setup catalystFixture(CatalystStub::Query query = detonate, Hook observe = {}) {
    auto s = example();
    s.definitions[primer] = {1, {{EffectType::Poison, Recipient::SelectedEnemy, 6}}};
    s.definitions[trigger] = {1, {{EffectType::Detonate, Recipient::SelectedEnemy, 2}}};
    auto& p = s.players.front();
    p.deck = {primer, trigger, primer, trigger};
    p.preset = p.deck;
    p.makePlayerAbility = [query, observe] { return std::make_unique<CatalystStub>(query, observe); };
    return s;
}

void catalystPlay() {
    int calls = 0;
    auto s = catalystFixture(detonate, [&](const AbilityContext& c, const Event& e) {
        if (e.type == EventType::Played && e.card->definition == trigger) {
            ++calls;
            CHECK(!c.enemy.poison && !c.enemy.shield && c.enemy.health == 20);
            sameEffects(c.playedEffects, {{EffectType::Detonate, Recipient::SelectedEnemy, 12}});
        }
        return AbilityPlan{c.parts, {}};
    });
    s.enemy.shield = 4;
    Battle b;
    const auto open = ok(b.start(s));
    const auto card = open.hand[1].card;
    const auto stacks = ok(b.play(me, open.hand[0].card.instance, enemy));
    CHECK(stacks.enemy.poison == 6 && stacks.hand[0].choices == std::vector<Actor>{enemy});
    CHECK(open.hand[1].effects[0].amount == 0 && stacks.hand[0].effects[0].amount == 12);
    const auto r = b.play(me, card.instance, enemy);
    const auto v = ok(r);
    checkAccepted(r, player, card, enemy);
    CHECK(v.version == stacks.version + 1 && v.energy == 1 && v.discardCount == 2);
    CHECK(v.hand.size() == 2 && v.hand[1].effects[0].amount == 0);
    CHECK(!v.enemy.poison && !v.enemy.shield && v.enemy.health == 20 && calls == 1);
    const EventType order[] = {EventType::PlayAccepted, EventType::Energy, EventType::Discarded,
        EventType::Poison, EventType::Shield, EventType::Health, EventType::Played};
    CHECK(r.events.size() == std::size(order));
    for (std::size_t i = 0; i < r.events.size(); ++i) {
        const auto& event = r.events[i];
        CHECK(event.type == order[i] && event.source == player);
        CHECK(event.card && event.card->instance == card.instance && event.card->definition == trigger);
        CHECK(event.target == (i == 1 || i == 2 ? player : enemy));
    }
    CHECK(r.events[3].before == 6 && !r.events[3].after);
    CHECK(r.events[4].before == 4 && !r.events[4].after);
    CHECK(r.events[5].before == 28 && r.events[5].after == 20);
    denied(b.play(me, card.instance, enemy), Error::NotInHand);
    denied(b.play(me, v.hand.back().card.instance, enemy), Error::ConditionNotMet);
    sameStep(r, b.replyFor(me, v.version).value());

    // Later poison starts from zero and still ticks normally.
    ok(b.play(me, v.hand.front().card.instance, enemy));
    const auto next = ok(b.endTurn(me));
    CHECK(next.enemy.health == 14 && next.enemy.poison == 5 && calls == 1);
}

void catalystReject() {
    int queries = 0;
    auto s = catalystFixture([&](const Unit& unit) {
        ++queries;
        return detonate(unit);
    });
    Battle b;
    const auto start = b.start(s);
    const auto v = ok(start);
    const auto id = v.hand[1].card.instance;
    denied(b.play(me, id, enemy), Error::ConditionNotMet);
    sameStep(start, b.replyFor(me, v.version).value());
    const auto ready = b.play(me, v.hand[0].card.instance, enemy);
    denied(b.play(me, id), Error::InvalidTarget);
    denied(b.play(me, id, train), Error::InvalidTarget);
    denied(b.play(me, id, Actor{Kind::Enemy, 987}), Error::InvalidTarget);
    denied(b.play(me, id, Actor{Kind::Player, enemy.id}), Error::InvalidTarget);
    denied(b.play(me, 0, enemy), Error::NotInHand);
    sameStep(ready, b.replyFor(me, ok(ready).version).value());
    CHECK(!queries);
    const auto accepted = b.play(me, id, enemy);
    CHECK(ok(accepted).enemy.health == 16 && queries == 1);
    CHECK(accepted.events.front().sequence == ready.events.back().sequence + 1);

    s.definitions[primer].cost = 3;
    Battle exhausted;
    ok(exhausted.start(s));
    const auto spent = exhausted.play(me, v.hand[0].card.instance, enemy);
    denied(exhausted.play(me, id, enemy), Error::InsufficientEnergy);
    sameStep(spent, exhausted.replyFor(me, ok(spent).version).value());
    CHECK(queries == 1);

    // With no adapter the fast path must also reject before mutating.
    auto unbound = catalystFixture();
    unbound.players.front().makePlayerAbility = {};
    Battle plain;
    ok(plain.start(unbound));
    const auto prior = plain.play(me, v.hand[0].card.instance, enemy);
    denied(plain.play(me, id, enemy), Error::ConditionNotMet);
    sameStep(prior, plain.replyFor(me, ok(prior).version).value());

    for (const auto& bad : std::vector<Definition>{
             {1, {{EffectType::Detonate, Recipient::Train, 2}}},
             {1, {{EffectType::Detonate, Recipient::SelectedEnemy, 0}}},
             {1, {{EffectType::Poison, Recipient::SelectedEnemy, 1},
                  {EffectType::Detonate, Recipient::SelectedEnemy, 2}}}}) {
        auto invalid = catalystFixture();
        invalid.definitions[trigger] = bad;
        Battle idle;
        denied(idle.start(invalid), Error::InvalidSetup);
    }
}

void catalystLimits() {
    const int limit = (std::numeric_limits<int>::max)();
    // Exact absorption, excess shield, lethal through shield, saturated product.
    for (int shield : {12, 18, 4, limit - 1}) {
        auto s = catalystFixture();
        s.enemy.shield = shield;
        s.enemy.health = shield == 4 ? 8 : 28;
        if (shield == limit - 1) s.definitions[primer].effects.front().amount = limit;
        Battle b;
        const auto v = ok(b.start(s));
        const auto ready = ok(b.play(me, v.hand[0].card.instance, enemy));
        CHECK(ready.hand.front().effects.front().amount == (shield == limit - 1 ? limit : 12));
        const auto out = b.play(me, v.hand[1].card.instance, enemy);
        const auto after = ok(out);
        CHECK(!after.enemy.poison && count(out, EventType::Poison) == 1);
        CHECK(count(out, EventType::Shield) == 1);
        if (shield == 4) {
            CHECK(out.result && out.result->outcome == Outcome::Victory && !after.enemy.health);
            CHECK(!after.intent && count(out, EventType::Finished) == 1 && !count(out, EventType::Played));
            CHECK(out.events.back().type == EventType::Finished && !count(out, EventType::AttackCancelled));
            denied(b.play(me, v.hand[3].card.instance, enemy), Error::Finished);
        } else {
            CHECK(!out.result && count(out, EventType::Played) == 1);
            CHECK(after.enemy.shield == (shield == 18 ? 6 : 0));
            CHECK(after.enemy.health == (shield == limit - 1 ? 27 : 28));
        }
    }
}

void catalystTeam() {
    auto s = catalystFixture();
    s.players.push_back(duo().players.back());
    auto& peer = s.players.back();
    peer.deck = {primer, trigger};
    peer.preset = peer.deck;
    int watched = 0;
    attach(peer, [&](const AbilityContext& ctx, const Event& e) {
        if (e.type == EventType::Played && e.card->definition == trigger) {
            ++watched;
            CHECK(e.source == player && !e.card->instance && ctx.owner.actor == mate);
            CHECK(ctx.enemy.poison == 0 && ctx.enemy.health == 16);
        }
        return AbilityPlan{ctx.parts, {}};
    });
    Battle b;
    const auto opening = ok(b.start(s));
    const auto initial = b.view(other).value();
    const auto instance = opening.hand[1].card.instance;
    const auto peerCard = initial.hand[1].card.instance;
    const auto stack = b.play(other, initial.hand[0].card.instance, enemy);
    CHECK(ok(stack).enemy.poison == 6);
    const auto ready = b.replyFor(me, stack.state->version).value();
    CHECK(ok(ready).hand[1].effects[0].amount == 12);
    denied(b.play(other, instance, enemy), Error::NotInHand);
    denied(b.play(other, peerCard, enemy), Error::ConditionNotMet);
    denied(b.play(me, instance, mate), Error::InvalidTarget);
    sameStep(ready, b.replyFor(me, ready.state->version).value());
    sameStep(stack, b.replyFor(other, stack.state->version).value());

    ok(b.endTurn(other));
    denied(b.play(other, peerCard, enemy), Error::WrongPhase);
    const auto r = b.play(me, instance, enemy);
    const auto mine = ok(r);
    const auto visible = b.replyFor(other, mine.version).value();
    const auto theirs = ok(visible);
    CHECK(watched == 1 && !mine.enemy.poison && !theirs.enemy.poison);
    CHECK(mine.enemy.health == 16 && theirs.enemy.health == 16);
    CHECK(mine.energy == 2 && theirs.energy == 2 && theirs.ended && !mine.ended);
    CHECK(theirs.hand.size() == 1 && theirs.hand[0].card.instance == peerCard);
    CHECK(count(visible, EventType::Discarded) == 0 && count(visible, EventType::Played) == 1);
    for (const auto& e : visible.events) {
        CHECK(e.card && e.card->definition == trigger && !e.card->instance);
        CHECK(e.source == player && !e.relicId);
    }
    CHECK(ok(b.endTurn(me)).enemy.health == 16);

    // Permission follows the acting seat, independent of seat order and player ID.
    s.players[1].makePlayerAbility = s.players[0].makePlayerAbility;
    s.players[0].makePlayerAbility = {};
    Battle reversed;
    const auto a = ok(reversed.start(s));
    const auto second = reversed.view(other).value().hand[1].card;
    const auto stacked = reversed.play(me, a.hand[0].card.instance, enemy);
    denied(reversed.play(me, a.hand[1].card.instance, enemy), Error::ConditionNotMet);
    sameStep(stacked, reversed.replyFor(me, ok(stacked).version).value());
    ok(reversed.endTurn(me));
    const auto hit = reversed.play(other, second.instance, enemy);
    CHECK(ok(hit).enemy.health == 16 && !hit.state->enemy.poison);
    checkAccepted(hit, mate, second, enemy);
    CHECK(hit.state->energy == 2 && hit.state->players[0].ended);
    CHECK(reversed.view(me)->hand.back().effects[0].amount == 0);
}

void catalystRollback() {
    // Fail the request itself, then fail after consuming poison, shield and health.
    std::optional<AbilityRequest> answer;
    bool throws = false, veto = false;
    auto s = catalystFixture([&](const Unit&) {
        if (throws) throw std::runtime_error("invalid catalyst callback");
        return answer;
    });
    s.enemy.shield = 4;
    s.players.push_back(duo().players.back());
    attach(s.players.back(), [&](const AbilityContext& ctx, const Event& e) {
        AbilityPlan plan{ctx.parts, {}};
        if (veto && e.type == EventType::Played && e.card->definition == trigger) {
            CHECK(!ctx.enemy.poison && ctx.enemy.health == 20 && !ctx.enemy.shield);
            plan.requests = {{Change::TrainShield, train, 3}, {Change::Detonate, enemy, 2}};
        }
        return plan;
    });
    Battle b, clean;
    const auto opening = ok(b.start(s));
    ok(clean.start(s));
    const auto id = opening.hand[1].card.instance;
    const auto before = b.play(me, opening.hand[0].card.instance, enemy);
    sameStep(before, clean.play(me, opening.hand[0].card.instance, enemy));
    const auto version = before.state->version;
    const auto peer = b.replyFor(other, version).value();
    const auto reject = [&](Error error) {
        denied(b.play(me, id, enemy), error);
        sameStep(before, b.replyFor(me, version).value());
        sameStep(peer, b.replyFor(other, version).value());
        CHECK(!b.replyFor(me, version + 1) && !b.replyFor(other, version + 1));
    };
    reject(Error::ConditionNotMet);
    throws = true;
    reject(Error::InvalidAbilityPlan);
    throws = false;
    for (const auto& invalid : std::vector<AbilityRequest>{
             {Change::Poison, enemy, 2}, {Change::Detonate, train, 2},
             {Change::Detonate, {Kind::Enemy, 99}, 2}, {Change::Detonate, enemy, 0},
             {Change::Detonate, enemy, -1}, {Change::Detonate, enemy, 3},
             {Change::Detonate, enemy, 2, 11}}) {
        answer = invalid;
        reject(Error::InvalidAbilityPlan);
    }
    answer = AbilityRequest{Change::Detonate, enemy, 2};
    veto = true;
    reject(Error::InvalidAbilityPlan);
    veto = false;
    const auto replay = b.play(me, id, enemy);
    sameStep(replay, clean.play(me, id, enemy));
    sameStep(b.replyFor(other, replay.state->version).value(),
             clean.replyFor(other, replay.state->version).value());
}

void abilityTiming() {
    auto s = example();
    s.train.health = 8;
    s.maxTrainDurability = 12;
    s.definitions[Shot].effects = {{EffectType::Shield, Recipient::Train, 2},
                                   {EffectType::Poison, Recipient::SelectedEnemy, 3}};
    std::vector<AbilityContext> calls;
    attach(s.players[0], [&](const AbilityContext& c, const Event& e) {
        calls.push_back(c);
        AbilityPlan plan{c.parts, {}};
        if (e.type == EventType::Started)
            plan.requests = {{Change::TrainShield, train, 4, 92}};
        if (e.type == EventType::Played)
            plan = {c.parts + 1, {{Change::Repair, train, 20},
                                  {Change::Poison, enemy, 1, 92},
                                  {Change::TrainShield, train, 1, 11}}};
        if (e.type == EventType::RoundEnded && c.energy)
            plan.requests = {{Change::ShieldAfterReset, train, 3, 11}};
        return plan;
    });
    Battle b;
    const auto start = b.start(s);
    const auto first = ok(start);
    CHECK(calls.size() == 1 && calls[0].energy == 0 && calls[0].playedEffects.empty());
    CHECK(start.events[1].type == EventType::Shield && first.train.shield == 4);
    const auto id = first.hand.front().card.instance;
    denied(b.play(me, id, train), Error::InvalidTarget);
    CHECK(calls.size() == 1);
    const auto play = b.play(me, id, enemy);
    const auto after = ok(play);
    CHECK(calls.size() == 2 && calls.back().train.shield == 6 && calls.back().enemy.poison == 3);
    sameEffects(calls.back().playedEffects, first.hand.front().effects);
    CHECK(after.parts == 1 && after.train.health == 12 && after.train.shield == 7);
    CHECK(after.enemy.poison == 4 && count(play, EventType::Played) == 1);
    const auto n = play.events.size();
    CHECK(play.events[n-3].type == EventType::Health && !play.events[n-3].relicId);
    CHECK(play.events[n-2].relicId == 92 && play.events[n-1].relicId == 11);
    const auto end = b.endTurn(me);
    const auto next = ok(end);
    CHECK(calls.size() == 3 && calls.back().energy == 2 && calls.back().train.health == 9);
    CHECK(calls.back().playedEffects.empty() && next.energy == 3 && next.enemy.health == 24);
    CHECK(next.train.shield == 3 && !next.pendingTrainShield);
    CHECK(count(end, EventType::PendingTrainShield) == 2);
    CHECK(end.state->round == 2 && count(end, EventType::Played) == 0);
    const auto cannon = next.hand.front().card.instance;
    ok(b.play(me, cannon, enemy));
    const auto spent = ok(b.play(me, next.hand[1].card.instance, enemy));
    CHECK(!spent.energy && spent.train.health == 12 && spent.parts == 3);
    const auto noGrant = b.endTurn(me);
    CHECK(!ok(noGrant).train.shield && !count(noGrant, EventType::PendingTrainShield));
    CHECK(calls.back().energy == 0);
}

void abilityTeam() {
    auto s = duo();
    s.intents = {{train, 1}};
    std::vector<Actor> owners;
    std::vector<int> energy;
    std::vector<Id> instances;
    for (auto& p : s.players) {
        attach(p, [&](const AbilityContext& c, const Event& e) {
            owners.push_back(c.owner.actor);
            AbilityPlan plan{c.parts, {}};
            if (e.type == EventType::Played) {
                instances.push_back(e.card.value().instance);
                if (e.source == c.owner.actor)
                    plan = {1, {{Change::TrainShield, train, 2, 92}}};
            }
            if (e.type == EventType::RoundEnded) {
                energy.push_back(c.energy);
                plan.requests = {{Change::ShieldAfterReset, train, 2, 11}};
            }
            return plan;
        });
    }
    Battle b;
    const auto first = ok(b.start(s));
    const auto play = b.play(me, first.hand.front().card.instance, enemy);
    CHECK(ok(play).parts == 1 && play.events.back().relicId == 92);
    CHECK(instances == std::vector<Id>({first.hand.front().card.instance, 0}));
    const auto peer = b.replyFor(other, play.state->version).value();
    CHECK(!ok(peer).parts && !count(peer, EventType::Parts));
    for (const auto& e : peer.events) CHECK(!e.relicId && (!e.card || !e.card->instance));
    ok(b.endTurn(other));
    CHECK(owners.size() == 4 && energy.empty());
    const auto end = b.endTurn(me);
    const auto v = ok(end);
    CHECK(owners == std::vector<Actor>({player, mate, player, mate, player, mate}));
    CHECK(energy == std::vector<int>({2, 3}));
    CHECK(v.train.health == 12 && v.train.shield == 4 && !v.pendingTrainShield);
    const auto partner = b.replyFor(other, v.version).value();
    for (const auto* reply : {&end, &partner}) {
        CHECK(count(*reply, EventType::PendingTrainShield) == 2);
        std::vector<int> shields;
        for (const auto& e : reply->events) {
            if (e.type == EventType::Shield) shields.push_back(e.after);
            if (e.type == EventType::PendingTrainShield || e.relicId)
                CHECK(e.source == reply->state->player.actor);
        }
        CHECK(shields == std::vector<int>({1, 0, 2, 4}));
    }
}

void abilityStop() {
    for (int mode : {0, 1, 2}) {
        auto s = example();
        s.enemy.health = 4;
        int plays = 0, rounds = 0;
        attach(s.players.front(), [&](const AbilityContext& c, const Event& e) {
            if (e.type == EventType::Played) ++plays;
            if (e.type == EventType::RoundEnded) ++rounds;
            return AbilityPlan{c.parts, {}};
        });
        if (mode == 2) s.intents = {{player, 14}};
        Battle b;
        const auto v = ok(b.start(s));
        if (mode == 1) ok(b.play(me, v.hand[3].card.instance, enemy));
        const auto last = mode == 0 ? b.play(me, v.hand[0].card.instance, enemy) : b.endTurn(me);
        CHECK(ok(last).phase == Phase::Finished && plays == (mode == 1 ? 1 : 0) && !rounds);
        CHECK(count(last, EventType::Finished) == 1);
    }
}

void abilityRollback() {
    auto s = duo();
    for (auto& p : s.players) {
        p.deck.resize(4);
        p.preset = p.deck;
    }
    IntentProbe probe{{mate, 6}};
    s.intents.clear();
    s.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    EventType failAt = EventType::Started;
    AbilityPlan bad{};
    for (auto& p : s.players) {
        attach(p, [&](const AbilityContext& c, const Event& e) {
            if (c.owner.actor == mate && e.type == failAt) return bad;
            if (e.type == EventType::RoundEnded)
                return AbilityPlan{c.parts, {{Change::ShieldAfterReset, train, 2, 11}}};
            return AbilityPlan{c.parts + 1, {{Change::TrainShield, train, 1}}};
        });
    }
    Battle b, control;
    for (const AbilityPlan& invalid : std::vector<AbilityPlan>{
             {-1, {}}, {0, {{Change::TrainShield, train, 0}}},
             {0, {{Change::Repair, {Kind::Train, 44}, 2}}},
             {0, {{Change::Poison, train, 1}}}, {0, {{Change::ShieldAfterReset, train, 1}}},
             {0, {{Change::TrainShield, train, 1, 5}}},
             {0, {{Change::TrainShield, train, 1, 92}, {Change::Repair, train, 1}}},
             {0, {{Change::TrainShield, train, 1, 11}, {Change::Repair, train, 1, 92}}}}) {
        bad = invalid;
        denied(b.start(s), Error::InvalidAbilityPlan);
        CHECK(!b.view(me) && !b.view(other));
    }
    failAt = EventType::Played;
    const auto start = b.start(s);
    sameStep(start, control.start(s));
    const auto before = b.replyFor(other, start.state->version).value();
    const auto id = start.state->hand.front().card.instance;
    denied(b.play(me, id, enemy), Error::InvalidAbilityPlan);
    sameStep(start, b.replyFor(me, start.state->version).value());
    sameStep(before, b.replyFor(other, start.state->version).value());
    failAt = EventType::RoundEnded;
    sameStep(b.play(me, id, enemy), control.play(me, id, enemy));
    const auto wait = b.endTurn(other);
    sameStep(wait, control.endTurn(other));
    const auto v = wait.state->version;
    const auto first = b.replyFor(me, v).value();
    denied(b.endTurn(me), Error::InvalidAbilityPlan);
    sameStep(first, b.replyFor(me, v).value());
    sameStep(wait, b.replyFor(other, v).value());
    // Fail even later: deferred grants, reshuffles and both draws have already run.
    failAt = EventType::Finished;
    probe.answer = {enemy, 1};
    denied(b.endTurn(me), Error::InvalidIntent);
    CHECK(probe.calls.back().train.shield == 4);
    sameStep(first, b.replyFor(me, v).value());
    sameStep(wait, b.replyFor(other, v).value());
    probe.answer = {mate, 6};
    const auto retry = b.endTurn(me);
    CHECK(retry.state.value().train.shield == 4);
    sameStep(retry, control.endTurn(me));
    sameStep(b.replyFor(other, retry.state->version).value(),
             control.replyFor(other, retry.state->version).value());
}

}  // namespace

int main(int argc, char** argv) {
    const std::map<std::string, void(*)()> cases{
        {"catalyst_play", catalystPlay}, {"catalyst_reject", catalystReject},
        {"catalyst_limits", catalystLimits}, {"catalyst_team", catalystTeam},
        {"catalyst_rollback", catalystRollback},
        {"ability_timing", abilityTiming}, {"ability_team", abilityTeam},
        {"ability_stop", abilityStop}, {"ability_rollback", abilityRollback},
        {"coop", coop}, {"coop_privacy", coopPrivacy}, {"coop_outcomes", coopOutcomes},
        {"coop_rollback", coopRollback},
        {"scenario", scenario}, {"setup", setup}, {"instances", instances}, {"rejection", rejection},
        {"roster", roster}, {"player_id", playerId}, {"invalid_player", invalidPlayer},
        {"piles", piles}, {"shields", shields}, {"lethal", lethal}, {"replay", replay}};
    if (argc != 2 || !cases.count(argv[1])) return 2;
    try {
        cases.at(argv[1])();
        std::cout << argv[1] << " passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
