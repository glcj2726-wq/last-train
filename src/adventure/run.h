#pragma once

#include "app/battle_session.h"
#include <array>
#include <random>

namespace adventure {

enum class Step { Battle, Reward, Route, Supply, Summary };
enum class Station { None, Repair, Supply };

struct Encounter {
    EnemyType enemy;
    std::uint32_t seed;
};

// Each scene captures the run and its current revision. A revision is consumed
// once, even if successive BattleHosts both assign battleId 1.
class Run {
public:
    using Revision = std::uint64_t;
    static constexpr int repairLimit = 4;
    static constexpr int stationShield = 10;
    static constexpr int firstAidLimit = 6;
    static constexpr std::array<Encounter, 3> chapter{{
        {EnemyType::Raider, 2026},
        {EnemyType::TrackBreaker, 2027},
        {EnemyType::ArmoredCommander, 2028}
    }};

    Run(app::Seat starter, std::uint32_t rewardSeed);
    // Only the regular solo escort earns equipment. Explicit custom seats keep their loadout.
    static content::Relic startingRelic(battle::Id role);
    static Run escort(battle::Id player, battle::Id role, std::uint32_t rewardSeed);
    Step step() const { return step_; }
    Revision revision() const { return revision_; }
    // Only completed stops count. Choosing a supply card is still part of the stop.
    const std::vector<Station>& stations() const { return stations_; }
    std::size_t battleIndex() const { return stations_.size(); }
    const Encounter& encounter() const { return chapter.at(battleIndex()); }
    const app::Seat& seat() const { return seat_; }
    const app::TrainCondition& train() const { return train_; }
    const content::Character& character() const;
    const std::vector<battle::Id>& choices() const { return choices_; }
    const std::vector<battle::Id>& rewards() const { return rewards_; }
    std::optional<battle::Outcome> outcome() const { return outcome_; }
    int repairAmount() const;
    int firstAidAmount() const;

    bool finishBattle(Revision expected, const battle::Result& result);
    bool pick(Revision expected, battle::Id card);
    bool visit(Revision expected, Station station);
    bool restart(Revision expected);

private:
    void advance(Step next);
    void offerCards(bool supply);
    void depart(Station station);

    bool escort_ = false;
    app::Seat seat_;
    app::TrainCondition train_;
    std::mt19937 random_;
    Step step_ = Step::Battle;
    Revision revision_ = 0;
    std::vector<Station> stations_;
    std::vector<battle::Id> choices_, rewards_;
    std::optional<battle::Outcome> outcome_;
};
} // namespace adventure
