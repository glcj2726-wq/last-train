#include "adventure/run.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace adventure {

Run::Run(app::Seat starter, std::uint32_t rewardSeed)
    : seat_(std::move(starter)), random_(rewardSeed) {
    if (!seat_.playerId || seat_.progress ||
        content::rewardPool(content::roleFromId(seat_.roleId)).size() < 4)
        throw std::invalid_argument("Expected a fresh seat with at least four reward types");
}

content::Relic Run::startingRelic(battle::Id role) {
    return content::roleFromId(role) == content::Role::Engineer
        ? content::Relic::Armor : content::Relic::Amplifier;
}

Run Run::escort(battle::Id player, battle::Id role, std::uint32_t rewardSeed) {
    Run run({player, role, {startingRelic(role)}}, rewardSeed);
    run.escort_ = true;
    return run;
}

const content::Character& Run::character() const {
    return content::catalog().characters.at(content::roleFromId(seat_.roleId));
}

void Run::advance(Step next) {
    step_ = next;
    ++revision_;
}

int Run::repairAmount() const {
    return (std::min)(repairLimit, train_.maximum - train_.current);
}

int Run::firstAidAmount() const {
    if ((step_ != Step::Route && step_ != Step::Supply) ||
        chapter.at(battleIndex() + 1).enemy != EnemyType::ArmoredCommander)
        return 0;
    return (std::min)(firstAidLimit, character().health - seat_.progress->health);
}

void Run::offerCards(bool supply) {
    choices_ = content::rewardPool(content::roleFromId(seat_.roleId));
    if (supply) {
        // Exclude the previous pick only. Other copies in the deck are legal.
        choices_.erase(std::remove(choices_.begin(), choices_.end(), rewards_.back()), choices_.end());
    }
    std::shuffle(choices_.begin(), choices_.end(), random_);
    choices_.resize(3);
    advance(supply ? Step::Supply : Step::Reward);
}

bool Run::finishBattle(Revision expected, const battle::Result& result) {
    if (expected != revision_ || step_ != Step::Battle) return false;
    const auto found = result.healthByPlayer.find(seat_.playerId);
    if (found == result.healthByPlayer.end() || found->second < 0 || found->second > character().health ||
        result.durability < 0 || result.durability > train_.maximum)
        return false;
    const bool victory = result.outcome == battle::Outcome::Victory;
    if (victory && (!found->second || !result.durability)) return false;

    // The run owns the complete deck, including cards not drawn in battle.
    if (!seat_.progress) seat_.progress = app::PlayerProgress{found->second, character().deck};
    else seat_.progress->health = found->second;
    train_.current = result.durability;
    train_.openingShield = 0;
    if (victory && battleIndex() + 1 < chapter.size()) {
        if (escort_ && battleIndex() == 0) seat_.equipment.push_back(content::Relic::Battery);
        offerCards(false);
    } else {
        outcome_ = result.outcome;
        advance(Step::Summary);
    }
    return true;
}

bool Run::pick(Revision expected, battle::Id card) {
    if (expected != revision_ || (step_ != Step::Reward && step_ != Step::Supply) ||
        std::find(choices_.begin(), choices_.end(), card) == choices_.end())
        return false;
    seat_.progress->deck.push_back(card);
    rewards_.push_back(card);
    choices_.clear();
    if (step_ == Step::Reward) advance(Step::Route);
    else depart(Station::Supply);
    return true;
}

bool Run::visit(Revision expected, Station station) {
    if (expected != revision_ || step_ != Step::Route ||
        (station != Station::Repair && station != Station::Supply))
        return false;
    if (station == Station::Repair) {
        train_.current += repairAmount();
        depart(station);
    } else {
        offerCards(true);
    }
    return true;
}

void Run::depart(Station station) {
    // Both paths consume the same revision when the station is complete.
    seat_.progress->health += firstAidAmount();
    train_.openingShield = stationShield;
    stations_.push_back(station);
    advance(Step::Battle);
}

bool Run::restart(Revision expected) {
    if (expected != revision_ || step_ != Step::Summary) return false;
    seat_.progress.reset();
    if (escort_) seat_.equipment = {startingRelic(seat_.roleId)};
    train_ = {};
    stations_.clear();
    choices_.clear();
    rewards_.clear();
    outcome_.reset();
    advance(Step::Battle);
    return true;
}
} // namespace adventure
