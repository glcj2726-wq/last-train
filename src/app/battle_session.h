#pragma once

#include "adventure/enemy.h"
#include "content/battle_adapter.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace app {
using battle::Id;
using Number = std::uint64_t;

struct PlayerProgress {
    int health;
    std::vector<Id> deck;
};

struct TrainCondition {
    int current = 12, maximum = 12;
    int openingShield = 0; // This encounter only, before start-of-battle relics.
};

struct Seat {
    Id playerId;
    Id roleId; // 1 engineer, 2 researcher
    std::vector<content::Relic> equipment{};
    std::optional<PlayerProgress> progress{};
};

struct Play {
    Id instance;
    std::optional<battle::Actor> target;
};

// Identity comes from the trusted connection, never the request payload.
struct Request {
    Id battleId;
    Number requestId, expectedVersion;
    std::optional<Play> card; // empty means end turn
};

struct Update {
    Id battleId, recipient;
    Number requestId; // zero for opening or another player's action
    battle::Reply reply;
    bool reselect = false; // stale request: replace the view, never replay
};

// One endpoint per local player, including the host. Run on the game thread.
class BattleSession {
public:
    using Send = std::function<void(Request)>;
    using Notify = std::function<void(const Update&)>;
    BattleSession(Id local, Send send, Notify notify);
    BattleSession(const BattleSession&) = delete;
    BattleSession& operator=(const BattleSession&) = delete;

    bool enter(Id confirmedBattle, const Update& opening); // only after the room confirms start
    bool receive(const Update& update);
    bool play(Id instance, std::optional<battle::Actor> target = std::nullopt);
    bool endTurn();
    void leave();
    bool waiting() const { return pending_ != 0; }
    const std::optional<battle::View>& view() const { return view_; }

private:
    bool submit(std::optional<Play> card);
    Id local_;
    Send send_;
    Notify notify_;
    std::optional<battle::View> view_;
    Id lastOpened_ = 0;
    Number next_ = 0, pending_ = 0;
};

// Solo and host only. Keep this object alive across rematches.
// Deliver enqueues one private message per recipient; it must not reenter the host.
class BattleHost {
public:
    using Deliver = std::function<void(Update)>;
    using Starter = std::function<battle::PlayerSetup(content::Role, Id)>;
    explicit BattleHost(Deliver deliver, Starter starter = {});
    battle::Error start(Id local, std::vector<Seat> seats, std::uint32_t seed,
                        TrainCondition train = {},
                        adventure::EnemyType enemyType = adventure::EnemyType::Raider);
    bool apply(Id boundPlayer, const Request& request);
    void refresh(Id boundPlayer, const Request& stale);
    void leave();
    Id battleId() const { return current_; }
    Number version() const { return version_; }

private:
    void publish(battle::Reply primary, Number requestId);
    Deliver deliver_;
    Starter starter_;
    Id current_ = 0, last_ = 0;
    Number version_ = 0;
    std::vector<Id> players_;
    std::unique_ptr<battle::Battle> fight_;
};
} // namespace app
