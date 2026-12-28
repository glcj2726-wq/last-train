#include "app/battle_session.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace app {
using battle::Error;

namespace {
bool personal(const Update& u, Id local) {
    const auto& v = u.reply.state;
    return u.recipient == local && v && v->battleId == u.battleId &&
           v->player.actor == battle::Actor{battle::Kind::Player, local} &&
           (!u.reply.result || u.reply.result->battleId == u.battleId);
}
} // namespace

BattleSession::BattleSession(Id local, Send send, Notify notify)
    : local_(local), send_(std::move(send)), notify_(std::move(notify)) {}

bool BattleSession::enter(Id confirmedBattle, const Update& opening) {
    if (view_ || confirmedBattle != opening.battleId || opening.battleId <= lastOpened_ ||
        opening.requestId || opening.reselect || opening.reply.result ||
        opening.reply.error != Error::None || !personal(opening, local_) ||
        opening.reply.state->version != 1 || opening.reply.state->phase != battle::Phase::Player)
        return false;
    lastOpened_ = opening.battleId;
    view_ = opening.reply.state;
    notify_(opening);
    return true;
}

bool BattleSession::submit(std::optional<Play> card) {
    if (!view_ || waiting() || view_->phase != battle::Phase::Player ||
        next_ == std::numeric_limits<Number>::max()) return false;
    pending_ = ++next_;
    send_({view_->battleId, pending_, view_->version, card});
    return true; // queued, not necessarily accepted
}

bool BattleSession::play(Id instance, std::optional<battle::Actor> target) {
    return submit(Play{instance, target});
}

bool BattleSession::endTurn() {
    return submit(std::nullopt);
}

bool BattleSession::receive(const Update& u) {
    if (!view_ || u.recipient != local_ || u.battleId != view_->battleId ||
        view_->phase == battle::Phase::Finished) return false;
    const bool mine = u.requestId != 0;
    if (mine && u.requestId != pending_) return false;
    if (u.reply.error != Error::None) {
        if (!mine || u.reply.state || u.reply.result || !u.reply.events.empty()) return false;
        pending_ = 0;
    } else {
        if (!personal(u, local_)) return false;
        const auto& state = *u.reply.state;
        // Only a full terminal delivery can finish the session. A stale refresh
        // may arrive first and has neither the last play nor the team result.
        if ((state.phase == battle::Phase::Finished) != u.reply.result.has_value()) return false;
        if (u.reselect) {
            if (!mine || !u.reply.events.empty() || u.reply.result) return false;
        } else if (state.version <= view_->version) {
            // An intervening newer update may have overtaken the acknowledgement.
            if (mine) pending_ = 0;
            return false;
        }
        if (mine || state.phase == battle::Phase::Finished) pending_ = 0;
        if (state.version < view_->version) {
            // A late refresh still asks for manual selection, using our newer view.
            Update latest = u;
            latest.reply.state = view_;
            notify_(latest);
            return true;
        }
        view_ = state;
    }
    notify_(u);
    return true;
}

void BattleSession::leave() {
    view_.reset();
    pending_ = 0;
}

BattleHost::BattleHost(Deliver deliver, Starter starter)
    : deliver_(std::move(deliver)), starter_(std::move(starter)) {}

Error BattleHost::start(Id local, std::vector<Seat> seats, std::uint32_t seed,
                        TrainCondition train, adventure::EnemyType enemyType) {
    if (fight_) return Error::AlreadyStarted;
    if (train.openingShield < 0 || seats.empty() || seats.size() > 2 || last_ == std::numeric_limits<Id>::max() ||
        std::none_of(seats.begin(), seats.end(), [local](const Seat& s) { return s.playerId == local; }))
        return Error::InvalidSetup;
    if (seats.size() == 2) {
        if (seats[0].playerId == seats[1].playerId || seats[0].roleId == seats[1].roleId)
            return Error::InvalidSetup;
        if (seats[1].roleId == 1) std::swap(seats[0], seats[1]);
    }
    battle::Setup setup;
    setup.battleId = last_ + 1;
    setup.seed = seed;
    setup.train = {{battle::Kind::Train, 1}, train.current, train.openingShield};
    setup.maxTrainDurability = train.maximum;
    setup.definitions = content::catalog().definitions;
    try {
        for (const auto& seat : seats) {
            if (!seat.playerId) return Error::InvalidSetup;
            battle::PlayerSetup player{};
            if (seat.progress) {
                player.unit = {{battle::Kind::Player, seat.playerId}, seat.progress->health};
                player.deck = seat.progress->deck;
                content::bindAbilities(player, seat.roleId, seat.equipment);
            } else if (starter_) {
                // Preserve custom fixture abilities unless equipment is explicitly requested.
                player = starter_(content::roleFromId(seat.roleId), seat.playerId);
                if (player.unit.actor.id != seat.playerId) return Error::InvalidSetup;
                player.roleId = seat.roleId;
                if (!seat.equipment.empty())
                    content::bindAbilities(player, seat.roleId, seat.equipment);
            } else {
                player = content::makeStarter(seat.playerId, seat.roleId, seat.equipment);
            }
            setup.players.push_back(std::move(player));
        }
        adventure::configureEnemy(setup, enemyType, 1);
    } catch (const std::invalid_argument&) {
        return Error::InvalidSetup;
    }
    auto candidate = std::make_unique<battle::Battle>();
    auto opening = candidate->start(setup);
    if (opening.error != Error::None) return opening.error;
    fight_ = std::move(candidate);
    for (const auto& seat : seats) players_.push_back(seat.playerId);
    current_ = last_ = setup.battleId;
    publish(std::move(opening), 0);
    return Error::None;
}

void BattleHost::publish(battle::Reply primary, Number requestId) {
    const auto actor = primary.state->player.actor.id;
    version_ = primary.state->version;
    // Capture both snapshots before any transport callback can run.
    std::optional<Update> peer;
    for (const Id id : players_) {
        if (id == actor) continue;
        auto personalReply = fight_->replyFor({current_, id}, version_).value();
        peer = Update{current_, id, 0, std::move(personalReply)};
    }
    deliver_({current_, actor, requestId, std::move(primary)});
    if (peer) deliver_(std::move(*peer));
}

void BattleHost::refresh(Id bound, const Request& stale) {
    if (!fight_ || !stale.requestId || stale.battleId != current_) return;
    battle::Reply reply;
    reply.state = fight_->view({current_, bound});
    if (!reply.state) return;
    deliver_({current_, bound, stale.requestId, std::move(reply), true});
}

bool BattleHost::apply(Id bound, const Request& r) {
    if (!fight_ || !r.requestId || r.battleId != current_ ||
        std::find(players_.begin(), players_.end(), bound) == players_.end())
        return false;
    // The room checks versions before dispatch. Also guard the final mutation boundary.
    if (r.expectedVersion != version_) {
        refresh(bound, r);
        return false;
    }
    const battle::Action actor{current_, bound};
    auto reply = r.card ? fight_->play(actor, r.card->instance, r.card->target)
                        : fight_->endTurn(actor);
    if (reply.error != Error::None) {
        deliver_({current_, bound, r.requestId, std::move(reply)});
        return false;
    }
    publish(std::move(reply), r.requestId);
    return true;
}

void BattleHost::leave() {
    fight_.reset();
    players_.clear();
    current_ = 0;
    version_ = 0;
}
} // namespace app
