#include "adventure/enemy.h"
#include "adventure/raider_behavior.h"
#include "content/catalog.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace battle;
using content::Role;

// Keep checks active in Release builds.
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

constexpr Actor player{Kind::Player, 31}, train{Kind::Train, 52}, enemy{Kind::Enemy, 73};
constexpr Action me{104, player.id};
constexpr Id gas = 5, coveringShot = 6, corrosiveRound = 7;

void threshold() {
    const adventure::RaiderBehavior raider;
    IntentContext ctx{1, {player, 14}, {train, 2}, {enemy, 28}};
    auto check = [&](Actor target, int damage) {
        const auto intent = raider.chooseIntent(ctx);
        CHECK(intent.target == target && intent.damage == damage);
    };
    check(train, 10);
    ctx.round = 2;
    ctx.train.health = 4;
    check(train, 4);
    ctx.train.health = 5;
    check(player, 9);
    ctx.train.health = 4;
    check(train, 4);
    ctx.round = 3;
    check(train, 4);
}

Setup encounter(Role role, Id firstCard) {
    const auto& data = content::catalog();
    auto pilot = data.starter(role, player.id);
    // Pin only the card under test without depending on catalog order.
    pilot.preset = pilot.deck;
    auto& order = *pilot.preset;
    auto first = std::find(order.begin(), order.end(), firstCard);
    CHECK(first != order.end());
    std::iter_swap(order.begin(), first);
    Setup setup{me.battleId, {pilot}, {train, 12}, {}, data.definitions, {}};
    adventure::configureRaider(setup, enemy.id);
    return setup;
}

int count(const Reply& reply, EventType type) {
    return static_cast<int>(std::count_if(reply.events.begin(), reply.events.end(),
        [type](const Event& e) { return e.type == type; }));
}

void checkPreview(const View& view, Actor target, int damage) {
    CHECK(view.intent && view.intent->target == target && view.intent->damage == damage);
}

void checkAnnouncement(const Reply& reply, Actor target, int damage) {
    CHECK(reply.error == Error::None && reply.state);
    checkPreview(*reply.state, target, damage);
    CHECK(count(reply, EventType::Announced) == 1);
    for (const auto& e : reply.events) {
        if (e.type == EventType::Announced) {
            CHECK(e.source == enemy && e.target == target && e.after == damage);
        }
    }
}

void playOpening(Battle& battle, const Setup& setup) {
    const auto open = battle.start(setup);
    checkAnnouncement(open, train, 10);
    CHECK(open.state->round == 1 && !open.state->hand.empty());
    const auto play = battle.play(me, open.state->hand.front().card.instance, enemy);
    CHECK(play.error == Error::None && play.state);
    CHECK(count(play, EventType::Announced) == 0);
    checkPreview(*play.state, train, 10);
    const auto view = battle.view(me);
    CHECK(view && view->version == play.state->version);
    checkPreview(*view, train, 10);
}

void roleScenario(Role role) {
    Battle battle;
    const bool engineer = role == Role::Engineer;
    playOpening(battle, encounter(role, engineer ? coveringShot : corrosiveRound));
    const auto second = battle.endTurn(me);
    checkAnnouncement(second, engineer ? player : train, engineer ? 9 : 4);
    CHECK(second.state->round == 2 && second.state->player.health == 14);
    CHECK(second.state->train.health == (engineer ? 8 : 2));
    const auto afterAttack = battle.endTurn(me);
    CHECK(afterAttack.error == Error::None && afterAttack.state);
    if (engineer) {
        CHECK(!afterAttack.result && afterAttack.state->round == 3);
        CHECK(afterAttack.state->player.health == 5 && afterAttack.state->train.health == 8);
        checkAnnouncement(afterAttack, player, 9);
    } else {
        CHECK(afterAttack.result && afterAttack.result->outcome == Outcome::TrainLost);
        CHECK(afterAttack.state->player.health == 14 && afterAttack.state->train.health == 0);
        CHECK(!afterAttack.state->intent && count(afterAttack, EventType::Announced) == 0);
    }
}

void poisonCancel() {
    Battle battle;
    auto setup = encounter(Role::Researcher, gas);
    setup.enemy.health = 4;
    playOpening(battle, setup);
    const auto end = battle.endTurn(me);
    CHECK(end.result && end.result->outcome == Outcome::Victory);
    CHECK(end.state && !end.state->intent && end.state->enemy.health == 0);
    CHECK(end.state->train.health == 12 && end.state->player.health == 14);
    CHECK(count(end, EventType::AttackCancelled) == 1);
    CHECK(count(end, EventType::Announced) == 0);
}

void raiderSetup() {
    auto setup = encounter(Role::Engineer, coveringShot);
    setup.seed = 101;
    setup.train.health = 7;
    setup.maxTrainDurability = 12;
    setup.enemy = {{Kind::Enemy, 99}, 1, 3, 2};
    setup.makeEnemyBehavior = {};
    setup.intents = {{player, 5}};
    adventure::configureRaider(setup, enemy.id);
    CHECK(setup.intents.empty() && setup.makeEnemyBehavior);
    CHECK(setup.enemy.actor == enemy && setup.enemy.health == 28);
    CHECK(setup.enemy.shield == 0 && setup.enemy.poison == 0);
    CHECK(setup.battleId == me.battleId && setup.seed == 101);
    CHECK(setup.train.actor == train && setup.train.health == 7 && setup.maxTrainDurability == 12);
    Battle fight;
    checkAnnouncement(fight.start(setup), train, 10);
    adventure::configureRaider(setup, 0);
    CHECK(Battle{}.start(setup).error == Error::InvalidSetup);
}

// No shields on the two defenders in these fixtures, so check the emitted hit too.
void checkHit(const Reply& reply, Actor target, int amount) {
    CHECK(reply.error == Error::None && reply.state);
    int hits = 0;
    for (const auto& e : reply.events) {
        if (e.source == enemy && e.type == EventType::Health) {
            CHECK(e.target == target && e.before - e.after == amount);
            ++hits;
        }
    }
    CHECK(hits == 1);
}

void trackBreaker() {
    auto setup = encounter(Role::Engineer, coveringShot);
    setup.intents = {{player, 1}};
    setup.train.health = 30; // Survive all five unguarded hits.
    adventure::configureEnemy(setup, adventure::EnemyType::TrackBreaker, enemy.id);
    CHECK(setup.enemy.actor == enemy && setup.enemy.health == 36 && !setup.enemy.shield);
    CHECK(setup.intents.empty() && setup.makeEnemyBehavior);
    Battle fight;
    auto reply = fight.start(setup);
    for (const auto& attack : std::vector<Intent>{{train,10},{player,4},{train,8},{player,4},{train,8}}) {
        checkAnnouncement(reply, attack.target, attack.damage);
        reply = fight.endTurn(me);
        checkHit(reply, attack.target, attack.damage);
    }
    CHECK(reply.state->train.health == 4 && reply.state->player.health == 6);
}

Setup commanderSetup() {
    auto setup = encounter(Role::Engineer, coveringShot);
    setup.train.health = 24;
    adventure::configureEnemy(setup, adventure::EnemyType::ArmoredCommander, enemy.id);
    CHECK(setup.enemy.actor == enemy && setup.enemy.health == 50 && setup.enemy.shield == 6);
    return setup;
}

void commander() {
    for (int hp : {26, 25, 24}) {
        auto setup = commanderSetup();
        setup.enemy.health = hp;
        const Actor target = hp > 25 ? player : train;
        const int damage = hp > 25 ? 5 : 8;
        // The opening shield must never count toward the phase threshold.
        const auto intent = setup.makeEnemyBehavior()->chooseIntent(
            {2, setup.players.front().unit, setup.train, setup.enemy});
        CHECK(intent.target == target && intent.damage == damage);
        Battle fight;
        checkAnnouncement(fight.start(setup), train, 10);
        const auto second = fight.endTurn(me);
        checkHit(second, train, 10);
        CHECK(second.state->enemy.shield == 0 && second.state->enemy.health == hp);
        checkAnnouncement(second, target, damage);
        checkHit(fight.endTurn(me), target, damage);
    }
}

void commanderCrossing() {
    auto setup = commanderSetup();
    setup.enemy.health = 26;
    auto& pilot = setup.players.front();
    pilot.deck.assign(8, 1); // Shooting for 5 damage, including a hit on the opening shield.
    pilot.preset = pilot.deck;
    Battle fight;
    const auto first = fight.start(setup);
    checkAnnouncement(first, train, 10);
    const auto blocked = fight.play(me, first.state->hand.front().card.instance, enemy);
    CHECK(blocked.state && blocked.state->enemy.health == 26 && blocked.state->enemy.shield == 1);
    const auto second = fight.endTurn(me);
    checkAnnouncement(second, player, 5);
    const auto crossed = fight.play(me, second.state->hand.front().card.instance, enemy);
    CHECK(crossed.state && crossed.state->enemy.health == 21);
    CHECK(count(crossed, EventType::Announced) == 0);
    checkPreview(*crossed.state, player, 5);
    const auto third = fight.endTurn(me);
    checkHit(third, player, 5);
    checkAnnouncement(third, train, 8);
    checkHit(fight.endTurn(me), train, 8);

    auto poisoned = encounter(Role::Researcher, gas);
    adventure::configureEnemy(poisoned, adventure::EnemyType::ArmoredCommander, enemy.id);
    poisoned.enemy.health = 4;
    Battle cancel;
    playOpening(cancel, poisoned);
    const auto end = cancel.endTurn(me);
    CHECK(end.result && end.result->outcome == Outcome::Victory);
    CHECK(count(end, EventType::AttackCancelled) == 1 && end.state->train.health == 12);
}

// Researcher has the smaller player ID. Ties must still favor the engineer.
constexpr Actor researcher{Kind::Player, 11};
constexpr Action partner{me.battleId, researcher.id};

Setup coopSetup() {
    auto setup = encounter(Role::Engineer, coveringShot);
    setup.players.push_back(content::catalog().starter(Role::Researcher, researcher.id));
    setup.players[0].roleId = 1;
    setup.players[1].roleId = 2;
    return setup;
}

void coopTargets() {
    for (int health : {14, 11}) {
        auto setup = coopSetup();
        setup.players[1].unit.health = health;
        const Actor expected = health == 14 ? player : researcher;
        Battle fight;
        const auto start = fight.start(setup);
        checkAnnouncement(start, train, 10);
        const auto waiting = fight.endTurn(partner);
        CHECK(waiting.state && waiting.state->round == 1 && waiting.state->train.health == 12);
        CHECK(count(waiting, EventType::Announced) == 0);
        const auto shot = start.state->hand.at(0).card.instance;
        CHECK(fight.play(me, shot, enemy).error == Error::None);
        const auto next = fight.endTurn(me);
        checkAnnouncement(next, expected, 9);
        CHECK(next.state->round == 2 && next.state->train.health == 8);
        const auto second = fight.replyFor(partner, next.state->version);
        CHECK(second && second->state && second->state->player.actor == researcher);
        checkAnnouncement(*second, expected, 9);
        CHECK(fight.endTurn(me).error == Error::None);
        const auto hit = fight.endTurn(partner);
        CHECK(hit.state && hit.state->round == 3 && count(hit, EventType::Health) == 1);
        CHECK(hit.state->players.at(0).unit.health == (health == 14 ? 5 : 14));
        CHECK(hit.state->players.at(1).unit.health == (health == 14 ? 14 : 2));
    }
}

// Trigger a repair across the pursuit threshold without depending on a role adapter.
struct RepairOnPlay final : PlayerAbility {
    AbilityPlan onEvent(const AbilityContext& ctx, const Event& event) const override {
        AbilityPlan plan{ctx.parts, {}};
        if (event.type == EventType::Played && event.source == ctx.owner.actor) {
            plan.requests.push_back({AbilityChange::Repair, ctx.train.actor, 7});
        }
        return plan;
    }
};

void coopRepair() {
    auto setup = coopSetup();
    auto& engineer = setup.players.front();
    engineer.deck = {1};  // A single, repeatable shot with no shield.
    engineer.preset.reset();
    engineer.makePlayerAbility = [] { return std::make_unique<RepairOnPlay>(); };
    Battle fight;
    checkAnnouncement(fight.start(setup), train, 10);
    CHECK(fight.endTurn(partner).error == Error::None);
    const auto next = fight.endTurn(me);
    checkAnnouncement(next, train, 4);
    CHECK(next.state->train.health == 2);
    const auto repaired = fight.play(me, next.state->hand.at(0).card.instance, enemy);
    CHECK(repaired.state && repaired.state->train.health == 9);
    CHECK(count(repaired, EventType::Announced) == 0);
    checkPreview(*repaired.state, train, 4);
    checkPreview(fight.view(partner).value(), train, 4);
    CHECK(fight.endTurn(me).error == Error::None);
    const auto third = fight.endTurn(partner);
    CHECK(third.state && third.state->train.health == 5);
    checkAnnouncement(third, player, 9);
}
}  // namespace

int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        const std::string test = argv[1];
        if (test == "threshold") threshold();
        else if (test == "engineer") roleScenario(Role::Engineer);
        else if (test == "researcher") roleScenario(Role::Researcher);
        else if (test == "poison_cancel") poisonCancel();
        else if (test == "raider_setup") raiderSetup();
        else if (test == "track_breaker") trackBreaker();
        else if (test == "commander") commander();
        else if (test == "commander_crossing") commanderCrossing();
        else if (test == "coop_targets") coopTargets();
        else if (test == "coop_repair") coopRepair();
        else throw std::runtime_error("Unknown adventure test: " + test);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
