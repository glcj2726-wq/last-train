#include "app/battle_session.h"
#include "app/battle_inspection.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace app;
using battle::Error;
using battle::EventType;
using battle::Kind;
constexpr Id engineer = 31, researcher = 11;
const battle::Actor enemy{Kind::Enemy, 1}, train{Kind::Train, 1};

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

int count(const Update& u, EventType type) {
    return static_cast<int>(std::count_if(u.reply.events.begin(), u.reply.events.end(),
        [type](const auto& e) { return e.type == type; }));
}

struct Client {
    std::vector<Request> sent;
    std::vector<Update> seen;
    BattleSession session;
    explicit Client(Id id) : session(id, [this](Request r) { sent.push_back(r); },
        [this](const Update& u) { seen.push_back(u); }) {}
    const battle::View& view() const { return session.view().value(); }
    const Update& last() const { return seen.back(); }
};

struct Room {
    Client eng{engineer}, res{researcher};
    std::vector<Update> inbox;
    BattleHost game;
    explicit Room(BattleHost::Starter factory = {}) :
        game([this](Update u) { inbox.push_back(std::move(u)); }, std::move(factory)) {}

    void flush(bool opening = false) {
        for (const auto& u : inbox) {
            auto& c = u.recipient == engineer ? eng : res;
            CHECK(opening ? c.session.enter(game.battleId(), u) : c.session.receive(u));
        }
        inbox.clear();
    }

    void start(Id host = researcher) {
        const Seat e{engineer, 1}, r{researcher, 2};
        CHECK(game.start(host, {host == engineer ? e : r, host == engineer ? r : e}, 2026) == Error::None);
        CHECK(inbox.size() == 2 && inbox.front().recipient == engineer);
        flush(true);
    }

    void apply(Client& c, Error expected = Error::None) {
        const auto version = game.version();
        CHECK(game.apply(c.view().player.actor.id, c.sent.back()) == (expected == Error::None));
        CHECK(inbox.size() == (expected == Error::None ? 2u : 1u));
        flush();
        CHECK(!c.session.waiting() && c.last().reply.error == expected);
        CHECK(eng.view().version == res.view().version && eng.view().version == game.version());
        CHECK(game.version() == version + (expected == Error::None ? 1 : 0));
    }

    void end(Client& c, Error expected = Error::None) {
        CHECK(c.session.endTurn());
        apply(c, expected);
    }

    void preview(battle::Actor target, int damage) const {
        for (const Client* c : {&eng, &res}) {
            const auto& v = c->view();
            CHECK(v.intent && v.intent->target == target && v.intent->damage == damage);
            CHECK(v.version == game.version() && v.round == eng.view().round);
            CHECK(v.train.health == eng.view().train.health);
        }
    }
};

void personalPiles() {
    using T = battle::EventType;
    app::PersonalPiles piles;
    piles.open({6, 2, 1, 2, 1, 5, 3});
    battle::View v{};
    v.player.actor={battle::Kind::Player,engineer};
    v.drawCount=4;
    v.discardCount=1;
    v.hand={{{2,44},2,{},{}}, {{5,45},1,{},{}}};
    const battle::Actor peer{battle::Kind::Player,researcher};
    piles.observe(v,{{1,T::Discarded,peer,peer,0,0,battle::Card{7,99}},
                     {2,T::Discarded,v.player.actor,v.player.actor,0,0,battle::Card{1,33}}});
    const app::CardCounts rest{{1,1},{2,1},{3,1},{6,1}};
    CHECK(piles.complete() && piles.draw()==rest);
    CHECK(piles.discard().size()==1 && piles.discard().at(1)==1);
    piles.observe(v,{{3,T::Shuffled,{},peer}});
    CHECK(piles.draw()==rest && piles.discard().at(1)==1);
    v.discardCount=0;
    v.drawCount=5;
    piles.observe(v,{});
    CHECK(!piles.complete()); // No fabricated details after a missed event.
    piles.observe(v,{{4,T::Shuffled,{},v.player.actor}});
    CHECK(piles.complete() && piles.discard().empty() && piles.draw().at(1)==2);
    piles.open({7,7});
    v.hand.clear();
    v.drawCount=2;
    piles.observe(v,{});
    CHECK(piles.complete() && piles.draw().size()==1 && piles.draw().at(7)==2);
    // Follow two real, filtered streams across end-turn discard and a mid-draw shuffle.
    Room room;
    // Keep the train out of the raider's lethal second-round threshold.
    CHECK(room.game.start(researcher, {{researcher,2},{engineer,1}},2026,{12,12,10})==Error::None);
    room.flush(true);
    app::PersonalPiles left, right;
    const auto& roster=content::catalog().characters;
    left.open(roster.at(content::Role::Engineer).deck);
    right.open(roster.at(content::Role::Researcher).deck);
    const auto checkDeck = [](app::PersonalPiles& list,const Client& c) {
        list.observe(c.view(),c.last().reply.events);
        CHECK(list.complete());
        app::CardCounts actual=list.draw(), expected;
        for (auto [id,n] : list.discard()) actual[id]+=n;
        for (auto card : c.view().hand) ++actual[card.card.definition];
        for (auto id : content::catalog().characters.at(content::roleFromId(*c.view().roleId)).deck)
            ++expected[id];
        CHECK(actual==expected);
    };
    for (int turn=0;turn<=4;++turn) {
        if (turn) room.end(turn%2 ? room.eng : room.res);
        checkDeck(left,room.eng);
        checkDeck(right,room.res);
    }
    CHECK(room.eng.view().round==3 && room.res.view().round==3);
    CHECK(left.discard().empty() && right.discard().empty());
    CHECK(!left.draw().count(7) && !right.draw().count(6));
}

void poisonPreview(bool amplified) {
    using content::Relic;
    Room room;
    Seat owner{researcher, 2, {Relic::Battery}, PlayerProgress{14, {5, 7}}};
    Seat peer{engineer, 1};
    // Only the active player's equipment can affect the displayed card.
    (amplified ? owner : peer).equipment.push_back(Relic::Amplifier);
    CHECK(room.game.start(engineer, {owner, peer}, 2026) == Error::None);
    room.flush(true);

    const auto play = [&](Id id, int base, int damage) {
        const auto& before = room.res.view();
        const auto it = std::find_if(before.hand.begin(), before.hand.end(),
            [id](const auto& item) { return item.card.definition == id; });
        CHECK(it != before.hand.end());
        const auto preview = app::inspect(*it, before);
        const auto oldEnemy = before.enemy;
        CHECK(it->effects.back().amount == base);
        CHECK(app::cardRules(id).find(std::to_string(base)) != std::string::npos);
        CHECK(room.res.session.play(it->card.instance, enemy));
        room.apply(room.res);

        const auto& after = room.res.view().enemy;
        const int added = after.poison - oldEnemy.poison;
        CHECK(added == base + (amplified ? 1 : 0));
        CHECK(oldEnemy.health - after.health == damage);
        CHECK(preview.compact.find(std::to_string(added)) != std::string::npos);
        CHECK(preview.detail.find(std::to_string(added)) != std::string::npos);
        CHECK((preview.detail.find(std::to_string(base) + "+1") != std::string::npos) == amplified);
        if (damage) {
            CHECK(preview.compact.find(std::to_string(damage)) != std::string::npos);
            CHECK(preview.detail.find(std::to_string(damage)) != std::string::npos);
        }
    };
    play(5, 4, 0);
    play(7, 3, 6);

    if (amplified) {
        // One bonus per play, even for a custom card with two poison effects.
        using namespace battle;
        const Effect poison{EffectType::Poison, Recipient::SelectedEnemy, 2};
        const auto& view = room.res.view();
        const auto twice = app::inspect({{99,1},1,{enemy},{poison,poison}}, view);
        CHECK(twice.compact.find('3') != std::string::npos && twice.compact.find('2') != std::string::npos);
        CHECK(twice.detail.find("+1") == twice.detail.rfind("+1") && twice.detail.find("+1") != std::string::npos);
        const auto detonate = app::inspect({{8,2},1,{enemy},
            {{EffectType::Detonate, Recipient::SelectedEnemy, 18}}}, view);
        CHECK(detonate.compact.find("18") != std::string::npos && detonate.detail.find("+1") == std::string::npos);
    }
}

void researcherPreview() {
    const auto& catalog = content::catalog();
    const auto& deck = catalog.characters.at(content::Role::Researcher).deck;
    const auto id = content::catalystId;
    const bool inDeck = std::find(deck.begin(), deck.end(), id) != deck.end();
    CHECK(app::researcherHasCatalyst() == inDeck);
    const auto skill = app::skillText(2);
    const auto catalystName = content::catalystLabel().name;
    CHECK((skill.find(catalystName) != std::string::npos) == inDeck);
    CHECK(app::skillText(1).find(catalystName) == std::string::npos);
    if (!inDeck) {
        CHECK(skill.find(u8"\u65bd\u6bd2") != std::string::npos); // apply poison
        return;
    }

    CHECK(skill.find('2') != std::string::npos);
    CHECK(skill.find(u8"\u65e0\u6bd2") != std::string::npos); // requires poison
    CHECK(app::cardRules(id).find('2') != std::string::npos);
    const auto& effects = catalog.definitions.at(id).effects;
    CHECK(effects.size() == 1 && effects.front().type == battle::EffectType::Detonate);
    CHECK(effects.front().amount == 2);

    Room room;
    const Seat owner{researcher, 2, {}, PlayerProgress{14, {5, id}}};
    CHECK(room.game.start(engineer, {owner, {engineer, 1}}, 2026) == Error::None);
    room.flush(true);
    auto& client = room.res;
    const auto card = [&](Id definition) {
        const auto& hand = client.view().hand;
        const auto it = std::find_if(hand.begin(), hand.end(),
            [&](const auto& c) { return c.card.definition == definition; });
        CHECK(it != hand.end());
        return *it;
    };
    CHECK(!app::inspect(card(id), client.view()).unavailable.empty());
    CHECK(client.session.play(card(id).card.instance, enemy));
    room.apply(client, Error::ConditionNotMet);
    CHECK(client.session.play(card(5).card.instance, enemy));
    room.apply(client);
    CHECK(client.view().enemy.poison == 4);
    const auto preview = app::inspect(card(id), client.view());
    CHECK(preview.unavailable.empty() && preview.compact.find('8') != std::string::npos);
    const int health = client.view().enemy.health;
    CHECK(client.session.play(card(id).card.instance, enemy));
    room.apply(client);
    CHECK(client.view().enemy.poison == 0 && client.view().enemy.health == health - 8);
}

void cardPreview() {
    researcherPreview();
    poisonPreview(false);
    poisonPreview(true);

    using namespace battle;
    View v{};
    v.energy=2;
    v.enemy.poison=6;
    v.enemy.shield=4;
    CardView item{{8,97},1,{enemy},{{EffectType::Detonate,Recipient::SelectedEnemy,12}}};
    const auto data=app::inspect(item,v);
    CHECK(data.unavailable.empty());
    CHECK(data.detail.find("12")!=std::string::npos && data.compact.find("12")!=std::string::npos);
    CHECK(data.detail.find("24")==std::string::npos);
    item.effects.front().amount=9; // UI must use this preview, even when it differs from the sample rule.
    CHECK(app::inspect(item,v).detail.find("9")!=std::string::npos);
    v.enemy.poison=0;
    item.effects.front().amount=0;
    CHECK(!app::inspect(item,v).unavailable.empty());
    CHECK(app::inspect(item,v).compact.find("0")==std::string::npos);
    item={{6,21},2,{enemy},content::catalog().definitions.at(6).effects};
    v.energy=1;
    const auto cover=app::inspect(item,v);
    CHECK(!cover.unavailable.empty() && cover.compact.find('\n')!=std::string::npos);
}

void enemySelection() {
    using adventure::EnemyType;
    std::vector<Update> openings;
    BattleHost host([&](Update u) { openings.push_back(std::move(u)); });
    const Seat seat{engineer, 1};
    CHECK(host.start(engineer, {seat}, 2026, {}, static_cast<EnemyType>(99)) == Error::InvalidSetup);
    CHECK(openings.empty() && !host.battleId());

    for (const auto type : {EnemyType::TrackBreaker, EnemyType::ArmoredCommander, EnemyType::Raider}) {
        battle::Setup setup;
        setup.intents.push_back({train, 1});
        adventure::configureEnemy(setup, type, 73);
        CHECK((setup.enemy.actor == battle::Actor{Kind::Enemy, 73}));
        CHECK(setup.intents.empty() && setup.makeEnemyBehavior);
        CHECK(setup.makeEnemyBehavior() != setup.makeEnemyBehavior());

        CHECK(host.start(engineer, {seat}, 2026, {8, 12, 10}, type) == Error::None);
        CHECK(openings.size() == 1 && openings.front().reply.state);
        const auto& view = *openings.front().reply.state;
        CHECK(view.enemy.actor == enemy && view.enemy.health == setup.enemy.health);
        CHECK(view.train.health == 8 && view.train.shield == 10 && view.intent);
        host.leave();
        openings.clear();
    }
}

void start() {
    Room r;
    for (auto seats : std::vector<std::vector<Seat>>{
             {}, {{engineer, 0}}, {{engineer, 3}}, {{researcher, 2}}, {{engineer, 1}, {0, 2}},
             {{engineer, 1}, {engineer, 2}}, {{engineer, 1}, {researcher, 1}}}) {
        CHECK(r.game.start(engineer, seats, 1) == Error::InvalidSetup);
        CHECK(!r.game.battleId() && r.inbox.empty());
    }
    CHECK(!r.eng.session.endTurn());
    CHECK(r.game.start(engineer, {{engineer, 1}}, 2026) == Error::None);
    CHECK(r.inbox.size() == 1 && !r.eng.session.view());
    r.flush(true);
    CHECK(r.game.start(engineer, {{engineer, 1}}, 1) == Error::AlreadyStarted);
    const auto card = r.eng.view().hand.front();
    CHECK(r.eng.session.play(card.card.instance, card.choices.empty() ?
        std::nullopt : std::optional<battle::Actor>{enemy}));
    CHECK(r.game.apply(engineer, r.eng.sent.back()));
    r.flush();
    CHECK(r.eng.view().energy == 3 - card.cost);
    CHECK(r.eng.session.endTurn() && r.game.apply(engineer, r.eng.sent.back()));
    r.flush();
    CHECK(r.eng.view().round == 2 && r.eng.view().players.size() == 1);
    bool invalid = true;
    Room broken([&](content::Role role, Id id) {
        auto player = content::catalog().starter(role, id);
        if (invalid) player.deck.clear();
        return player;
    });
    CHECK(broken.game.start(engineer, {{engineer, 1}}, 0) == Error::InvalidSetup);
    CHECK(!broken.game.battleId() && broken.inbox.empty());
    invalid = false;
    broken.start();
    CHECK(broken.game.version() == 1);
}

using content::Relic;

void loadouts() {
    Room r;
    const Seat e{engineer, 1, {Relic::Armor, Relic::Battery}};
    const Seat b{researcher, 2, {Relic::Battery}};
    CHECK(r.game.start(researcher, {b, e}, 2026) == Error::None);
    r.flush(true);
    CHECK(r.eng.view().roleId == 1 && r.res.view().roleId == 2);
    CHECK(r.eng.view().relicIds == std::vector<Id>({1, 3}));
    CHECK(r.res.view().relicIds == std::vector<Id>{3});
    CHECK(r.eng.view().train.shield == 6 && r.res.view().train.shield == 6);
    r.end(r.res);
    CHECK(r.eng.view().round == 1 && !r.res.view().pendingTrainShield);
    r.end(r.eng);
    for (const Client* c : {&r.eng, &r.res}) {
        CHECK(c->view().train.health == 8 && c->view().train.shield == 6);
        CHECK(c->view().pendingTrainShield == 0 && c->view().energy == 3);
    }
    r.end(r.eng);
    r.end(r.res);
    CHECK(r.eng.view().round == 3 && r.res.view().train.shield == 6);
}

void carry() {
    Room r;
    r.start();
    r.eng.session.leave();
    r.res.session.leave();
    r.game.leave();
    const Seat e{engineer, 1, {Relic::Amplifier, Relic::Battery}, PlayerProgress{5, {4, 4, 4, 4, 4}}};
    const Seat b{researcher, 2, {Relic::Amplifier, Relic::Battery}, PlayerProgress{8, {7, 7, 7, 7}}};
    CHECK(r.game.start(researcher, {b, e}, 9, {10, 12}) == Error::None);
    r.flush(true);
    CHECK(r.eng.view().player.health == 5 && r.res.view().player.health == 8);
    CHECK(r.eng.view().drawCount == 1 && r.res.view().drawCount == 0);
    CHECK(r.eng.view().train.health == 10 && r.res.view().maxTrainDurability == 12);
    for (const auto& c : r.eng.view().hand) CHECK(c.card.definition == 4);
    for (const auto& c : r.res.view().hand) CHECK(c.card.definition == 7);
    CHECK(r.res.session.play(r.res.view().hand.front().card.instance, enemy));
    r.apply(r.res);
    CHECK(r.eng.view().enemy.poison == 4 && r.res.view().enemy.poison == 4);
    for (int i = 1; i <= 3; ++i) {
        CHECK(r.eng.session.play(r.eng.view().hand.front().card.instance));
        r.apply(r.eng);
        CHECK(r.eng.view().parts == i % 3 && r.res.view().parts == 0);
        CHECK(r.res.view().train.health == (i == 3 ? 12 : 10));
    }
    CHECK(r.eng.view().energy == 0 && r.res.view().energy == 1);
    r.end(r.eng);
    r.end(r.res);
    CHECK(r.eng.view().train.shield == 3 && r.res.view().train.shield == 3);
    CHECK(r.eng.view().energy == 3 && r.res.view().energy == 3);
}

void adventureEntry() {
    using content::Relic;
    constexpr Id id = 73;
    const Seat initial{id, 1, {Relic::Amplifier}};
    Client c{id};
    std::vector<Update> inbox;
    BattleHost host([&](Update u) { inbox.push_back(std::move(u)); },
        [](content::Role role, Id playerId) {
            auto starter = content::catalog().starter(role, playerId);
            if (role == content::Role::Engineer)
                starter.preset = std::vector<Id>{2, 4, 3, 4, 6, 5, 1, 3, 1, 4};
            return starter;
        });
    const auto deliver = [&](bool opening) {
        CHECK(inbox.size() == 1 && inbox.front().recipient == id);
        CHECK(opening ? c.session.enter(host.battleId(), inbox.front()) : c.session.receive(inbox.front()));
        inbox.clear();
    };
    const auto start = [&](const Seat& seat, TrainCondition train) {
        c.session.leave();
        host.leave();
        CHECK(host.start(id, {seat}, 2026, train) == Error::None);
        deliver(true);
    };
    const auto apply = [&] {
        CHECK(host.apply(id, c.sent.back()));
        deliver(false);
    };
    const auto end = [&] {
        CHECK(c.session.endTurn());
        apply();
    };
    const auto play = [&](Id definition) {
        const auto& hand = c.view().hand;
        const auto card = std::find_if(hand.begin(), hand.end(), [definition](const auto& value) {
            return value.card.definition == definition;
        });
        CHECK(card != hand.end());
        CHECK(c.session.play(card->card.instance, card->choices.empty() ? std::nullopt :
                             std::optional<battle::Actor>{card->choices.front()}));
        apply();
    };

    CHECK(host.start(id, {initial}, 2026, {8, 12, -1}) == Error::InvalidSetup);
    CHECK(!host.battleId() && inbox.empty());
    start(initial, {});
    CHECK(host.battleId() == 1 && c.view().player.health == 14 && c.view().train.shield == 0);
    CHECK(c.view().hand.size() + c.view().drawCount == 10);
    play(2);
    play(4);
    end();
    play(6);
    play(5);
    end();
    CHECK(c.view().enemy.health == 5);
    play(1);
    CHECK(c.last().reply.result);
    const auto result = *c.last().reply.result;
    CHECK(result.outcome == battle::Outcome::Victory);
    CHECK(result.healthByPlayer.at(id) == 5 && result.durability == 8);

    auto deck = content::catalog().characters.at(content::Role::Engineer).deck;
    deck.push_back(4);
    Seat next{id, 1, initial.equipment, PlayerProgress{result.healthByPlayer.at(id), deck}};
    for (int hp : {12, result.durability}) {
        if (hp == result.durability) next.progress->deck.push_back(1);
        start(next, {hp, 12, 10});
        const auto& v = c.view();
        CHECK(v.player.actor.id == id && v.player.health == 5 && v.roleId == 1);
        CHECK(v.train.health == hp && v.maxTrainDurability == 12 && v.train.shield == 10);
        CHECK(v.relicIds == std::vector<Id>{static_cast<Id>(Relic::Amplifier)});
        CHECK(v.parts == 0 && v.pendingTrainShield == 0);
        CHECK(v.hand.size() + v.drawCount == next.progress->deck.size());
        CHECK(v.intent && v.intent->damage == 10 && v.intent->target == train);
        end();
        CHECK(c.view().round == 2 && c.view().train.shield == 0 && c.view().train.health == hp);
    }

    // A player's saved deck is authoritative, including duplicate rewards.
    // Drawing three hands reaches every card before the first reshuffle.
    next.progress->health = 14;
    auto expected = next.progress->deck;
    std::sort(expected.begin(), expected.end());
    start(next, {8, 12, 10});
    std::vector<Id> actual;
    for (int round = 1; round <= 3; ++round) {
        CHECK(c.view().round == round && c.view().hand.size() == 4);
        for (const auto& card : c.view().hand) actual.push_back(card.card.definition);
        if (round < 3) end();
    }
    std::sort(actual.begin(), actual.end());
    CHECK(actual == expected);

    next.equipment = {Relic::Armor};
    start(next, {8, 12, 10});
    CHECK(c.view().train.shield == 16);
    end();
    CHECK(c.view().round == 2 && c.view().train.health == 8 && !c.view().train.shield);
    CHECK(std::any_of(c.last().reply.events.begin(), c.last().reply.events.end(), [](const auto& event) {
        return event.type == EventType::Shield && event.target == train && event.before == 6 && !event.after;
    }));
    start(next, {8, 12, 4});
    CHECK(c.view().train.shield == 10);
    start({id, 1}, {12, 12});
    CHECK(!c.view().train.shield && c.view().relicIds.empty() && c.view().player.health == 14);
    CHECK(c.view().hand.size() + c.view().drawCount == 10 && c.view().train.health == 12);
}

void retry() {
    Room r;
    const Seat e{engineer, 1, {Relic::Armor}};
    for (const Seat& bad : std::vector<Seat>{
            {researcher, 2, {Relic::Battery, Relic::Battery}},
            {researcher, 2, {static_cast<Relic>(99)}},
            {researcher, 2, {}, PlayerProgress{0, {1}}},
            {researcher, 2, {}, PlayerProgress{7, {}}},
            {researcher, 2, {}, PlayerProgress{7, {99}}}}) {
        CHECK(r.game.start(researcher, {bad, e}, 1) == Error::InvalidSetup);
        CHECK(r.inbox.empty() && !r.game.battleId() && !r.game.version());
    }
    CHECK(r.game.start(engineer, {e}, 1, {13, 12}) == Error::InvalidSetup);
    CHECK(r.inbox.empty() && !r.game.battleId());
    r.start();
    CHECK(r.game.battleId() == 1 && r.eng.view().relicIds.empty() && !r.res.view().train.shield);
}

void order() {
    for (Id host : {researcher, engineer}) {
        Room r;
        r.start(host);
        r.preview(train, 10);
        CHECK(r.eng.view().roleId == 1 && r.res.view().roleId == 2);
        for (const Client* c : {&r.eng, &r.res}) {
            const auto& v = c->view();
            CHECK(v.players.size() == 2 && v.players[0].unit.actor.id == engineer);
            CHECK(v.players[1].unit.actor.id == researcher && v.hand.size() == 4);
            CHECK(count(c->last(), EventType::Drew) == 4);
            for (const auto& e : c->last().reply.events)
                if (e.card) CHECK(e.target == v.player.actor && e.card->instance);
        }
        const auto id = r.res.view().hand[0].card.instance;
        CHECK(r.eng.session.play(id));
        r.apply(r.eng, Error::NotInHand);
        r.end(r.res);
        r.end(r.res, Error::WrongPhase);
        CHECK(r.res.session.play(id));
        r.apply(r.res, Error::WrongPhase);
        CHECK(r.eng.view().train.health == 12 && r.eng.view().round == 1);
        r.end(r.eng);
        r.preview(train, 4);
        CHECK(r.eng.view().train.health == 2 && r.res.view().round == 2);
        CHECK(count(r.res.last(), EventType::Health) == 1 && count(r.eng.last(), EventType::Health) == 1);
    }
}

// Pin the test card, without imposing a preset on production sessions.
battle::PlayerSetup fixture(content::Role role, Id id, Id definition) {
    auto p = content::catalog().starter(role, id);
    p.deck = {definition};
    p.preset = p.deck;
    return p;
}

void targeting() {
    for (int hp : {14, 11}) {
        Room r([hp](content::Role role, Id id) {
            auto p = fixture(role, id, id == engineer ? 6 : 7);
            if (id == researcher) p.unit.health = hp;
            return p;
        });
        r.start();
        r.end(r.res);
        const auto card = r.eng.view().hand.front();
        CHECK(card.card.definition == 6 && r.res.view().hand.front().card.definition == 7);
        CHECK(r.eng.session.play(card.card.instance, enemy));
        r.apply(r.eng);
        CHECK(r.eng.view().train.shield == 6 && r.res.view().enemy.health == 22);
        CHECK(count(r.res.last(), EventType::PlayAccepted) == 1);
        for (const auto& e : r.res.last().reply.events)
            if (e.card) CHECK(e.card->definition == 6 && !e.card->instance);
        r.end(r.eng);
        r.preview({Kind::Player, hp == 14 ? engineer : researcher}, 9);
        CHECK(r.eng.view().train.health == 8 && count(r.res.last(), EventType::Announced) == 1);
        r.end(r.eng);
        r.end(r.res);
        CHECK(r.eng.view().player.health == (hp == 14 ? 5 : 14));
        CHECK(r.res.view().player.health == (hp == 14 ? 14 : 2));
    }
}

struct Repair final : battle::PlayerAbility {
    battle::AbilityPlan onEvent(const battle::AbilityContext& c, const battle::Event& e) const override {
        battle::AbilityPlan plan{c.parts, {}};
        if (e.type == EventType::Played && e.source == c.owner.actor)
            plan.requests.push_back({battle::AbilityChange::Repair, c.train.actor, 7});
        return plan;
    }
};

void repair() {
    Room r([](content::Role role, Id id) {
        auto p = fixture(role, id, 1);
        if (id == engineer) p.makePlayerAbility = [] { return std::make_unique<Repair>(); };
        return p;
    });
    r.start();
    r.end(r.eng);
    r.end(r.res);
    r.preview(train, 4);
    CHECK(r.eng.session.play(r.eng.view().hand[0].card.instance, enemy));
    r.apply(r.eng);
    CHECK(r.eng.view().train.health == 9 && !count(r.res.last(), EventType::Announced));
    r.preview(train, 4);
    r.end(r.res);
    r.end(r.eng);
    CHECK(r.eng.view().train.health == 5);
    r.preview({Kind::Player, engineer}, 9);
}

void delivery() {
    Room r;
    r.start();
    CHECK(r.eng.session.endTurn() && !r.eng.session.endTurn() && !r.eng.session.play(1));
    CHECK(r.eng.sent.size() == 1 && r.res.session.endTurn());
    const auto req = r.eng.sent.back();
    CHECK(!r.game.apply(77, req) && r.inbox.empty());
    CHECK(r.game.apply(engineer, req));
    const auto ack = r.inbox[0], passive = r.inbox[1];
    CHECK(!r.res.session.receive(ack) && !r.eng.session.receive(passive));
    r.flush();
    CHECK(!r.eng.session.receive(ack) && !r.res.session.receive(passive));
    CHECK(r.res.session.waiting() && !r.eng.session.waiting());
    r.game.refresh(researcher, r.res.sent.back());
    CHECK(r.inbox.size() == 1);
    r.flush();
    CHECK(!r.res.session.waiting() && r.res.last().reselect && r.res.last().reply.events.empty());
    CHECK(r.res.sent.size() == 1 && r.game.version() == 2);
    r.end(r.res);
    CHECK(!r.res.session.receive(passive) && r.res.view().version == 3);
}

void finishRace() {
    for (bool refreshFirst : {true, false}) {
        Room r([](content::Role role, Id id) {
            auto p = fixture(role, id, 2);
            p.deck.push_back(1);
            p.preset = p.deck;
            return p;
        });
        r.start();
        for (auto* c : {&r.eng, &r.res}) {
            CHECK(c->session.play(c->view().hand[0].card.instance, enemy));
            r.apply(*c);
        }
        CHECK(r.eng.view().enemy.health == 4);
        CHECK(r.eng.session.play(r.eng.view().hand[0].card.instance, enemy));
        CHECK(r.res.session.play(r.res.view().hand[0].card.instance, enemy));
        CHECK(r.game.apply(engineer, r.eng.sent.back()));
        r.game.refresh(researcher, r.res.sent.back());
        CHECK(r.inbox.size() == 3);
        const auto& win = r.inbox[0];
        const auto& peer = r.inbox[1];
        const auto& stale = r.inbox[2];
        CHECK(stale.reselect && !stale.reply.result && stale.reply.state->phase == battle::Phase::Finished);
        const auto notices = r.res.seen.size();
        if (refreshFirst) {
            CHECK(!r.res.session.receive(stale) && r.res.session.waiting());
            CHECK(r.res.view().phase == battle::Phase::Player);
        }
        CHECK(r.eng.session.receive(win) && r.res.session.receive(peer));
        CHECK(!r.res.session.receive(stale) && !r.res.session.receive(peer));
        CHECK(!r.eng.session.receive(win) && r.res.seen.size() == notices + 1);
        for (const auto* c : {&r.eng, &r.res}) {
            CHECK(!c->session.waiting() && c->view().phase == battle::Phase::Finished);
            CHECK(c->last().reply.result.value().outcome == battle::Outcome::Victory);
            CHECK(count(c->last(), EventType::PlayAccepted) == 1);
            CHECK(count(c->last(), EventType::Finished) == 1);
        }
        CHECK(win.reply.result->healthByPlayer == peer.reply.result->healthByPlayer);
        for (const auto& e : peer.reply.events) if (e.card) CHECK(!e.card->instance);
    }
}

void rematch() {
    Room r;
    r.start();
    const auto opening = r.eng.last();
    Client newcomer(engineer);
    CHECK(!newcomer.session.enter(opening.battleId + 1, opening));
    r.end(r.eng);
    const auto old = r.eng.sent.back();
    r.end(r.res);
    r.end(r.eng);
    r.end(r.res);
    const auto previous = r.eng.last();
    for (auto* c : {&r.eng, &r.res}) {
        const auto result = c->last().reply.result.value();
        CHECK(result.outcome == battle::Outcome::TrainLost && result.durability == 0);
        CHECK(result.healthByPlayer.at(engineer) == 14 && result.healthByPlayer.at(researcher) == 14);
        CHECK(!c->session.endTurn());
        c->session.leave();
    }
    r.game.leave();
    CHECK(!r.eng.session.enter(old.battleId, opening));
    CHECK(!r.eng.session.enter(old.battleId + 1, opening));
    r.start(engineer);
    CHECK(r.game.battleId() != old.battleId && r.eng.session.endTurn());
    CHECK(!r.game.apply(engineer, old) && !r.eng.session.receive(previous));
    CHECK(r.eng.session.waiting() && r.inbox.empty() && r.eng.view().version == 1);
    r.apply(r.eng);
}
} // namespace

int main(int argc, char** argv) {
    const std::map<std::string, void(*)()> cases{
        {"adventure_entry", adventureEntry},
        {"loadouts", loadouts}, {"carry", carry}, {"retry", retry},
        {"personal_piles", personalPiles}, {"card_preview", cardPreview},
        {"enemy_selection", enemySelection}, {"start", start}, {"order", order}, {"targeting", targeting},
        {"repair", repair}, {"delivery", delivery}, {"rematch", rematch}, {"finish_race", finishRace}};
    if (argc != 2 || !cases.count(argv[1])) return 2;
    try {
        cases.at(argv[1])();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
