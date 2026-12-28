#include "battle_link.h"
#include "wire.h"
#include <charconv>
#include <stdexcept>

namespace net {
namespace {
constexpr app::Id hostId = 1, guestId = 2;
}
BattleLink::BattleLink(bool host, Send transmit, app::BattleSession::Notify notify)
    : BattleLink(host, std::move(transmit), [this](app::Id id, const app::Update& u) {
        if (local().view()) local().receive(u);
        else if (!local().enter(id, u)) throw std::runtime_error("Invalid opening");
    }) {
    endpoint.emplace(host ? hostId : guestId, [this](app::Request r){ submit(r); },
                     std::move(notify));
}

BattleLink::BattleLink(bool host, Send transmit, Deliver callback)
    : send(std::move(transmit)), deliver(std::move(callback)) {
    if (host) game = std::make_unique<app::BattleHost>(
        [this](app::Update u){ updates.push_back(std::move(u)); });
}

void BattleLink::submit(app::Request r) {
    if (confirmed && confirmed == r.battleId && r.requestId)
        requests.emplace_back(game ? hostId : guestId, r);
}

bool BattleLink::start(const Room& room) {
    if (!game || !room.playing() || confirmed) return false;
    auto role = [&](Seat seat){ return static_cast<app::Id>(room.player(seat).role); };
    if (game->start(hostId, {{hostId, role(Seat::Host)}, {guestId, role(Seat::Guest)}},
                    2026) != battle::Error::None) return false;
    confirmed = game->battleId();
    send("START " + std::to_string(confirmed));
    return true;
}

void BattleLink::apply(app::Id player, const app::Request& r) {
    if (!confirmed || r.battleId != confirmed || !r.requestId) return;
    auto& seat = history[player - 1];
    const auto it = seat.find(r.requestId);
    if (it != seat.end()) {
        // A conflicting ID is rejected with a private refresh, never a success replay.
        if (encode(it->second.request) != encode(r)) game->refresh(player, r);
        else updates.push_back(it->second.receipt);
        return;
    }
    if ((!seat.empty() && r.requestId < seat.rbegin()->first) ||
        r.expectedVersion != game->version()) {
        game->refresh(player, r);
    } else {
        game->apply(player, r);
    }
    // Store the actor's exact response, even when the teammate's update came first.
    for (auto pos = updates.rbegin(); pos != updates.rend(); ++pos) {
        if (pos->recipient == player && pos->requestId == r.requestId) {
            seat.emplace(r.requestId, Record{r, *pos});
            return;
        }
    }
}

void BattleLink::receive(const std::string& line) {
    if (game && line.rfind("PLAY ", 0) == 0) {
        if (auto r = decodeRequest(line.substr(5))) {
            requests.emplace_back(guestId, *r);
            return;
        }
    } else if (!game && !confirmed && line.rfind("START ", 0) == 0) {
        app::Id id{};
        const auto end = line.data() + line.size();
        auto parsed = std::from_chars(line.data()+6, end, id);
        if (parsed.ec == std::errc{} && parsed.ptr == end && id) {
            confirmed = id;
            return;
        }
    } else if (!game && line.rfind("UPDATE ", 0) == 0) {
        if (auto u = decodeUpdate(line.substr(7))) {
            if (confirmed && u->battleId == confirmed && u->recipient == guestId) updates.push_back(std::move(*u));
            return;
        }
    }
    throw std::runtime_error("Invalid battle message");
}

void BattleLink::pump() {
    while (!requests.empty()) {
        auto [player, r] = requests.front();
        requests.pop_front();
        if (game) apply(player, r);
        else send("PLAY " + encode(r));
    }
    while (!updates.empty()) {
        auto u = std::move(updates.front());
        updates.pop_front();
        if (game && u.recipient == guestId) send("UPDATE " + encode(u));
        else deliver(confirmed, u);
    }
}

void BattleLink::leave() {
    if (endpoint) endpoint->leave();
    if (game) game->leave();
    confirmed = 0;
    for (auto& seat : history) seat.clear();
    requests.clear();
    updates.clear();
}
}
