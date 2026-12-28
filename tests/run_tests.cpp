#include "adventure/run.h"
#include "app/battle_inspection.h"
#include "content_policy.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace adventure;
using battle::Id;
using battle::Outcome;
using content::Relic;
constexpr Id player = 73;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

battle::Result win(int durability) {
    // Each new scene may reuse 1. Only the player-specific HP is authoritative.
    return {1, Outcome::Victory, 14, durability, {{player, 5}}};
}

void rewards() {
    for (const Id role : {1u, 2u}) {
        const auto pool = content::rewardPool(content::roleFromId(role));
        std::set<Id> seen;
        bool offeredAgain = false, firstPickReturns = false;
        for (unsigned seed = 0; seed < 32; ++seed) {
            Run run({player, role, {Relic::Battery}}, seed);
            const auto first = run.revision();
            auto invalid = win(8);
            invalid.healthByPlayer.clear();
            CHECK(!run.finishBattle(first, invalid));
            CHECK(run.finishBattle(first, win(8)) && run.step() == Step::Reward);
            CHECK(!run.finishBattle(first, win(12)));
            const auto verify = [&] {
                std::set<Id> unique(run.choices().begin(), run.choices().end());
                CHECK(unique.size() == 3 && run.choices().size() == 3);
                for (Id card : unique) {
                    CHECK(std::find(pool.begin(), pool.end(), card) != pool.end());
                    seen.insert(card);
                }
            };
            verify();
            const auto offers = run.choices();
            const auto reward = run.revision();
            CHECK(!run.pick(reward, 999) && run.choices() == offers);
            CHECK(!run.visit(reward, Station::Repair));
            CHECK(run.pick(reward, offers[0]) && run.step() == Step::Route);
            CHECK(!run.pick(reward, offers[0]));
            const auto route = run.revision();
            CHECK(run.visit(route, Station::Supply) && run.step() == Step::Supply);
            CHECK(!run.visit(route, Station::Repair));
            verify();
            for (Id card : run.choices()) {
                CHECK(card != offers[0]);
                offeredAgain |= card == offers[1] || card == offers[2];
            }
            const Id second = run.choices().front();
            const auto supply = run.revision();
            CHECK(!run.pick(reward, second) && !run.pick(supply, offers[0]));
            CHECK(run.pick(supply, second) && !run.pick(supply, second));
            auto expected = run.character().deck;
            expected.push_back(offers[0]);
            expected.push_back(second);
            CHECK(run.seat().progress->deck == expected && expected.size() == 12);
            CHECK(run.seat().progress->health == 5 && run.seat().roleId == role);
            CHECK(run.seat().equipment == std::vector<Relic>{Relic::Battery});
            CHECK(run.train().current == 8 && run.train().openingShield == 10);
            CHECK(!run.finishBattle(first, win(8)));
            CHECK(run.finishBattle(run.revision(), win(8)));
            CHECK(!run.outcome() && run.step() == Step::Reward);
            verify();
            const Id latest = *std::find_if(run.choices().begin(), run.choices().end(),
                                            [&](Id id) { return id != offers[0]; });
            CHECK(run.pick(run.revision(), latest));
            CHECK(run.visit(run.revision(), Station::Supply));
            verify();
            for (Id id : run.choices()) {
                CHECK(id != latest);
                firstPickReturns |= id == offers[0];
            }
            CHECK(run.pick(run.revision(), run.choices().front()));
            CHECK(run.seat().progress->deck.size() == 14 && run.stations().size() == 2);
            CHECK(run.finishBattle(run.revision(), win(8)));
            CHECK(run.outcome() == Outcome::Victory && run.step() == Step::Summary);
        }
        CHECK(seen.size() == pool.size() && offeredAgain && firstPickReturns);
    }
}

void repair() {
    for (int durability : {1, 2, 8, 10, 12}) {
        Run run({player, 1}, 10);
        CHECK(run.finishBattle(run.revision(), win(durability)));
        CHECK(run.pick(run.revision(), run.choices().back()));
        const auto route = run.revision();
        CHECK(!run.visit(route, Station::None));
        CHECK(run.visit(route, Station::Repair) && !run.visit(route, Station::Repair));
        CHECK(run.step() == Step::Battle && run.stations() == std::vector<Station>{Station::Repair});
        CHECK(run.encounter().enemy == EnemyType::TrackBreaker);
        CHECK(run.train().current == (std::min)(12, durability+4));
        CHECK(run.train().maximum == 12 && run.train().openingShield == 10);
        CHECK(run.seat().progress->deck.size() == 11 && run.seat().progress->health == 5);
    }
}

void firstAid() {
    for (const auto station : {Station::Repair, Station::Supply}) {
        for (int hp : {1, 5, 8, 12, 14}) {
            Run run({player, 1}, 42);
            const auto first = run.revision();
            CHECK(run.finishBattle(first, win(8)));
            CHECK(run.pick(run.revision(), run.choices().front()));
            CHECK(run.firstAidAmount() == 0);
            CHECK(run.visit(run.revision(), Station::Repair));
            CHECK(run.seat().progress->health == 5);
            const auto battle = run.revision();
            auto result = win(10);
            result.healthByPlayer[player] = hp;
            CHECK(run.finishBattle(battle, result) && !run.finishBattle(battle, result));
            CHECK(run.pick(run.revision(), run.choices().front()));
            const auto expected = (std::min)(hp + 6, 14);
            CHECK(run.firstAidAmount() == expected - hp && !run.train().openingShield);
            const auto route = run.revision();
            CHECK(run.visit(route, station) && !run.visit(route, station));
            if (station == Station::Supply) {
                CHECK(run.seat().progress->health == hp && run.stations().size() == 1);
                CHECK(run.firstAidAmount() == expected - hp);
                const auto choose = run.revision();
                const auto card = run.choices().front();
                CHECK(run.pick(choose, card) && !run.pick(choose, card));
            }
            CHECK(!run.visit(route, Station::Repair) && !run.visit(run.revision(), Station::Supply));
            CHECK(run.step() == Step::Battle && run.encounter().enemy == EnemyType::ArmoredCommander);
            CHECK(run.seat().progress->health == expected && run.firstAidAmount() == 0);
            CHECK(run.train().current == (station == Station::Repair ? 12 : 10));
            CHECK(run.train().openingShield == 10 && run.stations().size() == 2);
            CHECK(!run.finishBattle(first, result) && !run.finishBattle(battle, result));
        }
    }
}

void restart() {
    for (std::size_t stage = 0; stage < Run::chapter.size(); ++stage) {
        for (auto outcome : {Outcome::Victory, Outcome::PlayerLost, Outcome::TrainLost}) {
            if (stage < 2 && outcome == Outcome::Victory) continue;
            Run run({player, 2, {Relic::Armor}}, 7);
            const auto original = run.revision();
            CHECK(!run.restart(original));
            for (std::size_t i = 0; i < stage; ++i) {
                CHECK(run.finishBattle(run.revision(), win(2)));
                CHECK(run.pick(run.revision(), run.choices().front()));
                CHECK(run.visit(run.revision(), Station::Repair));
            }
            auto result = win(6);
            result.outcome = outcome;
            if (outcome == Outcome::TrainLost) result.durability = 0;
            if (outcome == Outcome::PlayerLost) result.healthByPlayer[player] = 0;
            CHECK(run.finishBattle(run.revision(), result));
            CHECK(run.step() == Step::Summary && run.outcome() == outcome);
            CHECK(run.rewards().size() == stage && run.battleIndex() == stage);
            const auto terminal = run.revision();
            CHECK(run.restart(terminal) && !run.restart(terminal) && run.step() == Step::Battle);
            CHECK(!run.finishBattle(original, win(2)));
            CHECK(run.choices().empty() && run.rewards().empty() && !run.outcome());
            CHECK(run.seat().roleId == 2 && !run.seat().progress && run.stations().empty());
            CHECK(run.encounter().enemy == EnemyType::Raider && run.firstAidAmount() == 0);
            CHECK(run.character().deck.size() == 10 && run.character().health == 14);
            CHECK(run.train().current == 12 && run.train().openingShield == 0);
        }
    }
}

// Scripted first fights must not rely on a particular MSVC shuffle implementation.
// Battle::start checks the preset against the real starter deck.
app::BattleHost::Starter openingOrder(const app::Seat& seat, std::vector<Id> order) {
    if (order.empty()) return {};
    return [seat, order = std::move(order)](content::Role, Id id) {
        auto starter = content::makeStarter(id, seat.roleId);
        if (seat.progress) {
            starter.unit.health = seat.progress->health;
            starter.deck = seat.progress->deck;
        }
        starter.preset = order;
        return starter;
    };
}

// Model one menu-launched battle, including the fresh BattleHost per encounter.
struct Fight {
    app::Update last{};
    app::BattleHost host;
    app::Number request = 0;
    explicit Fight(const Run& run, std::vector<Id> preset = {})
        : host([this](app::Update u) { last = std::move(u); },
               openingOrder(run.seat(), preset)) {
        const auto& current = run.encounter();
        auto seat = run.seat();
        // Progress normally takes precedence over Starter. Only the ordered fixture
        // restores it inside Starter so Battle can validate the entire permutation.
        if (!preset.empty()) seat.progress.reset();
        CHECK(host.start(player, {seat}, current.seed, run.train(), current.enemy) == battle::Error::None);
    }
    const battle::View& view() const { return last.reply.state.value(); }
    void action(std::optional<app::Play> play = std::nullopt) {
        CHECK(host.apply(player, {host.battleId(), ++request, host.version(), play}));
    }
    void play(Id id) {
        const auto& hand = view().hand;
        const auto card = std::find_if(hand.begin(), hand.end(),
            [id](const auto& c){return c.card.definition == id;});
        CHECK(card != hand.end());
        const auto forecast=app::forecast(view(),&*card);
        CHECK(forecast.valid);
        action(app::Play{card->card.instance, card->choices.empty() ?
            std::nullopt : std::optional<battle::Actor>(card->choices.front())});
        CHECK(forecast.self.shield==view().player.shield && forecast.parts==view().parts);
        CHECK(forecast.train.shield==view().train.shield && forecast.train.health==view().train.health);
        CHECK(forecast.enemy.health==view().enemy.health && forecast.enemy.shield==view().enemy.shield);
        CHECK(forecast.enemy.poison==view().enemy.poison);
    }
};

void realBattles() {
    for (const auto station : {Station::Repair, Station::Supply}) {
        Run run({player, 1, {Relic::Amplifier}}, 61);
        Fight first(run, {2, 4, 3, 3,  6, 5, 4, 4,  1, 1});
        CHECK(first.view().train.shield == 0);
        first.play(2); first.play(4); first.action();
        first.play(6); first.play(5); first.action();
        first.play(1);
        CHECK(run.finishBattle(run.revision(), first.last.reply.result.value()));
        CHECK(run.step() == Step::Reward && run.train().current == 8);
        CHECK(run.pick(run.revision(), run.choices().front()));
        CHECK(run.visit(run.revision(), station));
        if (station == Station::Supply) CHECK(run.pick(run.revision(), run.choices().back()));
        Fight second(run);
        CHECK(second.host.battleId() == first.host.battleId());
        const auto& v = second.view();
        CHECK(v.player.health == 5 && v.parts == 0 && v.train.shield == 10);
        CHECK(v.maxTrainDurability == 12 && v.train.health == (station == Station::Repair ? 12 : 8));
        CHECK(v.hand.size() + v.drawCount == (station == Station::Repair ? 11u : 12u));
        CHECK(v.relicIds == std::vector<Id>{static_cast<Id>(Relic::Amplifier)});
        second.action();
        CHECK(second.view().train.shield == 0 && second.view().train.health == run.train().current);
        CHECK(second.view().enemy.health == 36 && second.view().intent->damage == 4);
        second.action();
        CHECK(second.view().player.health == 1 && second.view().intent->damage == 8);
        second.action();
        if (station == Station::Repair) second.action();
        CHECK(run.finishBattle(run.revision(), second.last.reply.result.value()));
        CHECK(run.outcome() == (station == Station::Repair ? Outcome::PlayerLost : Outcome::TrainLost));
        CHECK(run.restart(run.revision()));
        Fight fresh(run);
        CHECK(fresh.view().player.health == 14 && fresh.view().train.shield == 0);
    }
    for (const Id role : {1u, 2u}) {
        for (const auto station : {Station::Repair, Station::Supply}) {
            Run run({player, role, {Relic::Armor}}, 10);
            CHECK(run.finishBattle(run.revision(), win(2)));
            CHECK(run.pick(run.revision(), run.choices().front()));
            CHECK(run.visit(run.revision(), station));
            if (station == Station::Supply) CHECK(run.pick(run.revision(), run.choices().front()));
            Fight second(run);
            CHECK(second.view().train.shield == 16);
            second.action();
            CHECK(second.view().train.shield == 0);
            CHECK(second.view().intent->damage == 4 &&
                  second.view().intent->target == second.view().player.actor);
        }
    }
}

// The researcher has only one train guard. Prefer it, then offense.
void chooseReward(Run& run) {
    const auto& offer = run.choices();
    CHECK(offer.size() == 3);
    Id card = offer.front();
    if (run.seat().roleId == 2) {
        for (Id id : {4u, 7u, 2u, 5u, 8u}) {
            if (std::find(offer.begin(), offer.end(), id) != offer.end()) {
                card = id;
                break;
            }
        }
    }
    CHECK(run.pick(run.revision(), card));
}

void fragileTrain() {
    // Test low train durability with the current starter deck.
    Run run({player, 2}, 1);
    Fight opener(run, {2, 5, 1, 8,  7, 3, 3, 4,  5, 5});
    opener.play(2); opener.play(5); opener.action();
    opener.play(7); opener.action();
    CHECK(opener.last.reply.result && opener.last.reply.result->durability == 2);
    CHECK(run.finishBattle(run.revision(), *opener.last.reply.result));
    CHECK(run.pick(run.revision(), run.choices().front()));
    CHECK(run.visit(run.revision(), Station::Supply));
    CHECK(run.pick(run.revision(), run.choices().front()));
    Fight breaker(run);
    breaker.action();
    CHECK(breaker.view().train.health == 2 && breaker.view().train.shield == 0);
    breaker.action();
    CHECK(breaker.view().intent->damage == 8);
    breaker.action();
    CHECK(breaker.last.reply.result && run.finishBattle(run.revision(), *breaker.last.reply.result));
    CHECK(run.step() == Step::Summary && run.outcome() == Outcome::TrainLost);
    CHECK(run.train().current == 0 && run.stations().size() == 1 && run.rewards().size() == 2);
}

// The engineer script needs two gas cards from ordinary victories. Locate
// legal offers before playing, without probing any battle, hand or outcome.
// Supply picks are extra cards and never part of the scripted prefix.
Run fixedRun(Id role, Station first, bool escort) {
    const auto create=[&](unsigned seed){
        return escort ? Run::escort(player,role,seed) : Run({player,role},seed);
    };
    if (role == 2) return create(1);
    for (unsigned seed = 0; seed < 128; ++seed) {
        auto initial=create(seed);
        auto offers = initial;
        CHECK(offers.finishBattle(offers.revision(), win(8)));
        if (!offers.pick(offers.revision(), 5)) continue;
        CHECK(offers.visit(offers.revision(), first));
        if (first == Station::Supply) chooseReward(offers);
        CHECK(offers.finishBattle(offers.revision(), win(8)));
        if (offers.pick(offers.revision(), 5)) return initial;
    }
    throw std::runtime_error("could not obtain two legal gas rewards");
}

std::vector<Id> chapterOrder(const Run& run) {
    const auto stage = run.battleIndex();
    const bool engineer = run.seat().roleId == 1;
    std::vector<Id> order;
    if (engineer) {
        if (stage == 0) order = {2,4,3,4, 6,5,4,3, 1,1};
        if (stage == 1) order = {5,5,1,3, 2,1,3,4, 6,4,4};
        if (stage == 2) order = {5,5,5,4, 2,1,3,4, 6,1,3,4};
    } else {
        if (stage == 0) order = {2,5,1,8, 7,3,3,4, 5,5};
        if (stage == 1) order = {5,5,1,3, 2,3,4,7, 5,8};
        if (stage == 2) order = {5,5,5,4, 7,8,3,3, 2,1};
    }
    auto remaining = stage ? run.seat().progress->deck : run.character().deck;
    for (Id id : order) {
        const auto found = std::find(remaining.begin(), remaining.end(), id);
        CHECK(found != remaining.end());
        remaining.erase(found);
    }
    order.insert(order.end(), remaining.begin(), remaining.end());
    return order;
}

void playOrdered(Fight& fight, Id role, std::size_t stage) {
    if (role == 1) {
        if (stage == 0) {
            fight.play(2); fight.play(4); fight.action();
            fight.play(6); fight.play(5); fight.action();
            fight.play(1); fight.play(1);
        } else {
            fight.play(5); fight.play(5); fight.play(stage == 1 ? 1 : 5); fight.action();
            fight.play(2); fight.play(1); fight.action();
            if (stage == 2) { fight.play(6); fight.play(1); }
        }
    } else if (stage == 0) {
        fight.play(2); fight.play(5); fight.action();
        fight.play(7); fight.action();
    } else {
        fight.play(5); fight.play(5);
        // With the amplifier, omit the extra shot so the target survives to detonation.
        if (stage!=1 || fight.view().relicIds.empty()) fight.play(stage==1?1:5);
        fight.action();
        if (stage == 1) { fight.play(2); fight.action(); }
        else fight.play(7);
        const auto before = fight.view().enemy;
        CHECK(before.poison > 0 && before.shield == 0);
        fight.play(content::catalystId);
        CHECK(fight.view().enemy.poison == 0);
        CHECK(fight.view().enemy.health == (std::max)(0, before.health - 2 * before.poison));
        if (stage == 2 && !fight.last.reply.result) { fight.action(); fight.play(2); }
    }
    CHECK(fight.last.reply.result && fight.last.reply.result->outcome == Outcome::Victory);
}

void playShuffled(Fight& fight) {
    for (int action = 0; !fight.last.reply.result; ++action) {
        CHECK(action < 100);
        const auto& v = fight.view();
        if (v.enemy.poison >= v.enemy.health) {
            fight.action();
        } else if (v.enemy.poison >= 3 && v.energy && std::any_of(v.hand.begin(), v.hand.end(),
                       [](const auto& c) { return c.card.definition == content::catalystId; })) {
            fight.play(content::catalystId);
            CHECK(fight.view().enemy.poison == 0);
        } else if (const auto* pick = simulation::choose(v, true)) {
            fight.play(pick->card.definition);
        } else {
            fight.action();
        }
    }
}

void preview() {
    for (Id role:{1u,2u}) {
        auto run=Run::escort(player,role,2);
        CHECK(run.finishBattle(run.revision(),win(8)));
        chooseReward(run);
        CHECK(run.visit(run.revision(),Station::Repair));
        Fight next(run);
        CHECK(next.view().train.shield==(role==1?16:10));
        const auto threat=app::forecast(next.view());
        CHECK(!threat.loss && threat.absorbed==10 && !threat.cancelled);
        next.action();
        CHECK(next.view().train.shield==3 && next.view().train.health==12);
        CHECK(next.view().pendingTrainShield==0);
    }
    auto run=Run::escort(player,1,1);
    Fight f(run,{3,4,6,2, 4,1,1,3, 5,4});
    const auto v=f.view();
    auto shoot=v.hand[2];
    auto alternate=v.enemy;
    ++alternate.actor.id;
    CHECK(!app::forecast(v,&shoot,&alternate).valid);
    shoot.choices.push_back(alternate.actor);
    alternate.shield=30;
    const auto blocked=app::forecast(v,&shoot,&alternate);
    CHECK(blocked.valid && blocked.shieldHit>0 && !blocked.dealt);
    CHECK(blocked.train.shield>v.train.shield);
    CHECK(app::forecast(v,&shoot).dealt>0 && app::forecast(v).loss==4);
    CHECK(!app::acceptsTarget(shoot,v.train.actor));
    auto poisoned=v;
    poisoned.enemy.poison=poisoned.enemy.health;
    CHECK(app::forecast(poisoned).cancelled && !app::forecast(poisoned).loss);
    f.play(3);
    CHECK(f.view().player.shield==5 && app::forecast(f.view()).loss==4);
    f.play(4);
    CHECK(f.view().train.shield==12 && app::forecast(f.view()).loss==0);
    f.action();
    CHECK(!f.view().train.shield && !f.view().player.shield);
    f.play(4);
    CHECK(f.view().parts==2);
    f.action();
    CHECK(f.view().train.health==12);

    // Build legal full decks at each stop. Exercise the cap at 10/12 and 12/12.
    for (int left:{6,8}) {
        auto damaged=Run::escort(player,1,9);
        CHECK(damaged.finishBattle(damaged.revision(),win(left)));
        chooseReward(damaged);
        CHECK(damaged.visit(damaged.revision(),Station::Repair));
        auto order=damaged.seat().progress->deck;
        std::stable_partition(order.begin(),order.end(),[](Id id){return id==4;});
        Fight service(damaged,order);
        service.play(4);
        service.play(4);
        CHECK(service.view().parts==2);
        const auto cap=app::forecast(service.view(),&service.view().hand.front());
        CHECK(cap.valid && cap.repair==8-left && cap.train.health==12);
        service.play(4);
        CHECK(service.view().train.health==12 && service.view().parts==0);
    }

    auto boss=Run::escort(player,2,7);
    for (int i=0;i<2;++i) {
        CHECK(boss.finishBattle(boss.revision(),win(8)));
        chooseReward(boss);
        CHECK(boss.visit(boss.revision(),Station::Repair));
    }
    auto order=std::vector<Id>{8,5,5,3,7,5,1,2,3,4};
    for (auto id:boss.rewards()) order.push_back(id);
    Fight toxin(boss,order);
    CHECK(!app::forecast(toxin.view(),&toxin.view().hand.front()).valid);
    toxin.play(5);
    const auto burst=app::forecast(toxin.view(),&toxin.view().hand.front());
    CHECK(burst.valid && burst.dealt==4 && burst.shieldHit==6 && !burst.enemy.poison);
    toxin.play(8);
    CHECK(toxin.view().enemy.health==46 && !toxin.view().enemy.shield);
}

void chapter(bool shuffled,bool escort=false) {
    for (Id role : {1u, 2u}) {
        for (auto first : {Station::Repair, Station::Supply}) {
            for (auto second : {Station::Repair, Station::Supply}) {
                auto run = shuffled ? (escort?Run::escort(player,role,1):Run({player,role},1))
                                    : fixedRun(role,first,escort);
                const auto relic=role==1?Relic::Armor:Relic::Amplifier;
                const Station route[] = {first, second};
                for (std::size_t index = 0; index < 3; ++index) {
                    CHECK(run.battleIndex() == index && run.step() == Step::Battle);
                    Fight fight(run, shuffled ? std::vector<Id>{} : chapterOrder(run));
                    const auto& start = fight.view();
                    CHECK(start.enemy.health == (index == 0 ? 28 : index == 1 ? 36 : 50));
                    CHECK(start.enemy.shield == (index == 2 ? 6 : 0));
                    CHECK(start.train.shield == (index == 0 ? 0 : 10)+(escort && role==1?6:0));
                    if (escort) {
                        std::vector<Id> expected{static_cast<Id>(relic)};
                        if (index) expected.push_back(static_cast<Id>(Relic::Battery));
                        CHECK(start.relicIds==expected);
                    }
                    CHECK(start.train.health == run.train().current);
                    CHECK(start.hand.size() + start.drawCount == 10 + run.rewards().size());
                    CHECK(start.player.health == (index ? run.seat().progress->health : 14));
                    std::cout << "role=" << role << " stage=" << index+1
                              << " cards=" << start.hand.size()+start.drawCount
                              << " startHP=" << start.player.health;
                    if (shuffled) playShuffled(fight);
                    else playOrdered(fight, role, index);
                    const auto& result = fight.last.reply.result.value();
                    std::cout << " life=" << result.playerHealth << " train=" << result.durability
                              << " rounds=" << fight.view().round << '\n';
                    const auto ticket = run.revision();
                    CHECK(run.finishBattle(ticket, result) && !run.finishBattle(ticket, result));
                    if (escort) CHECK(run.seat().equipment.size()==(index || result.outcome==Outcome::Victory?2u:1u));
                    CHECK(run.seat().progress->health == result.healthByPlayer.at(player));
                    if (result.outcome != Outcome::Victory) {
                        CHECK(shuffled && run.step() == Step::Summary && run.outcome() == result.outcome);
                        CHECK((result.outcome == Outcome::TrainLost && result.durability == 0) ||
                              (result.outcome == Outcome::PlayerLost && result.playerHealth == 0));
                        CHECK(run.choices().empty() && run.stations().size() == index);
                        break;
                    }
                    CHECK(fight.view().enemy.health == 0);
                    if (index == 2) break;
                    CHECK(run.step() == Step::Reward);
                    if (!shuffled && role == 1) CHECK(run.pick(run.revision(), 5));
                    else chooseReward(run);
                    CHECK(run.visit(run.revision(), route[index]));
                    if (route[index] == Station::Supply) chooseReward(run);
                    CHECK(run.seat().progress->health == (index == 0 ? result.playerHealth :
                          (std::min)(14, result.playerHealth + 6)));
                }
                CHECK(run.step() == Step::Summary && run.outcome());
                if (!shuffled || run.outcome() == Outcome::Victory) {
                    CHECK(run.outcome() == Outcome::Victory);
                    CHECK(run.seat().progress->deck.size() == 12u + (first == Station::Supply) + (second == Station::Supply));
                    CHECK((run.stations() == std::vector<Station>{first, second}));
                }
                CHECK(run.restart(run.revision()));
                CHECK(!run.seat().progress && run.rewards().empty() && run.battleIndex() == 0);
                if (escort) CHECK(run.seat().equipment==std::vector<Relic>{relic});
            }
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string test = argc == 2 ? argv[1] : "";
        if (test == "rewards") rewards();
        else if (test == "repair") repair();
        else if (test == "restart") restart();
        else if (test == "real_battles") realBattles();
        else if (test == "first_aid") firstAid();
        else if (test == "escort") { chapter(false,true); chapter(true,true); }
        else if (test == "preview") preview();
        else if (test == "chapter") chapter(false);
        else if (test == "shuffled_chapter") chapter(true);
        else if (test == "fragile_train") fragileTrain();
        else return 2;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
