#include "app/battle_session.h"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error("session demo failed");
}
} // namespace

int main() {
    using namespace app;
    constexpr Id hostId = 11, guestId = 31;
    // Local stand-ins for the room's serialized command and delivery queues.
    std::optional<Request> fromHost, fromGuest;
    std::vector<Update> mailbox;
    BattleHost game([&](Update u) { mailbox.push_back(std::move(u)); });
    auto show = [](const Update& u) {
        std::cout << "player " << u.recipient;
        if (u.reselect) std::cout << " stale: select again";
        if (u.reply.error == battle::Error::WrongPhase) std::cout << " already ended";
        if (u.reply.state) {
            const auto& v = *u.reply.state;
            std::cout << " game " << v.battleId << " v" << v.version << " round " << v.round
                      << " train " << v.train.health << " energy " << v.energy;
        }
        if (u.reply.result) std::cout << " finished";
        std::cout << '\n';
    };
    BattleSession host(hostId, [&](Request r) { fromHost = r; }, show);
    BattleSession guest(guestId, [&](Request r) { fromGuest = r; }, show);
    auto deliver = [&](bool opening = false) {
        for (const auto& u : mailbox) {
            auto& endpoint = u.recipient == hostId ? host : guest;
            require(opening ? endpoint.enter(game.battleId(), u) : endpoint.receive(u));
        }
        mailbox.clear();
    };
    auto start = [&] {
        require(game.start(hostId, {{hostId, 2}, {guestId, 1}}, 2026) == battle::Error::None);
        require(mailbox.size() == 2 && mailbox.front().recipient == guestId);
        deliver(true);
    };
    require(game.start(hostId, {{hostId, 2}, {guestId, 2}}, 2026) == battle::Error::InvalidSetup);
    require(!host.view() && !guest.view() && mailbox.empty());
    std::cout << "invalid roles: still in room\n";
    start();
    auto select = [&] {
        const auto& card = guest.view()->hand.front();
        return guest.play(card.card.instance, card.choices.empty()
            ? std::nullopt : std::optional<battle::Actor>{card.choices.front()});
    };
    require(host.endTurn() && !host.endTurn() && select());
    const auto old = *fromHost;
    require(game.apply(hostId, old));
    const auto late = mailbox.back();
    deliver();
    require(guest.waiting() && fromGuest->expectedVersion != game.version());
    game.refresh(guestId, *fromGuest);
    deliver();
    require(!guest.waiting() && select()); // explicit new selection, no automatic retry
    require(game.apply(guestId, *fromGuest));
    deliver();
    require(host.endTurn() && !game.apply(hostId, *fromHost));
    deliver();
    require(guest.endTurn() && game.apply(guestId, *fromGuest));
    deliver();
    // Pass until the encounter ends, independent of the platform's shuffle order.
    for (int i = 0; i < 4 && guest.view()->phase != battle::Phase::Finished; ++i) {
        require(host.endTurn() && game.apply(hostId, *fromHost));
        deliver();
        require(guest.endTurn() && game.apply(guestId, *fromGuest));
        deliver();
    }
    require(guest.view()->phase == battle::Phase::Finished);
    host.leave();
    guest.leave();
    game.leave();
    start();
    require(!game.apply(hostId, old) && !guest.receive(late) && game.version() == 1);
    std::cout << "rematch: old request and late reply ignored\n";
    host.leave();
    guest.leave();
    game.leave();
    // Simulate a room supplying the next encounter's health, deck and equipment.
    const Seat engineer{guestId, 1, {content::Relic::Armor}, PlayerProgress{7, {4, 4, 4, 4}}};
    require(game.start(hostId, {{hostId, 2}, engineer}, 2026, {10, 12}) == battle::Error::None);
    deliver(true);
    require(guest.view()->player.health == 7 && guest.view()->train.shield == 6);
    for (int i = 0; i < 3; ++i) {
        require(select() && game.apply(guestId, *fromGuest));
        deliver();
    }
    require(host.view()->train.health == 12 && guest.view()->parts == 0);
    std::cout << "restored engineer HP 7, repair 10 -> 12/12\n";
}
