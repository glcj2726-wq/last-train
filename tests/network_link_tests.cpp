#include "network/battle_link.h"
#include "network/wire.h"
#include <stdexcept>

namespace {
void check(bool ok) {
    if (!ok) throw std::runtime_error("network battle link mismatch");
}
}

int main() {
    using namespace net;
    Room room;
    check(room.join());
    check(room.apply(Seat::Host, '2').empty() && room.apply(Seat::Guest, '1').empty());
    std::vector<std::string> toGuest, toHost;
    int refreshes = 0;
    BattleLink host(true, [&](auto line){ toGuest.push_back(line); }, [](auto&){});
    BattleLink guest(false, [&](auto line){ toHost.push_back(line); },
                     [&](const app::Update& u){ if (u.reselect) ++refreshes; });
    auto deliver = [&] {
        host.pump();
        for (const auto& line : toGuest) guest.receive(line);
        toGuest.clear();
        guest.pump();
    };
    auto start = [&] {
        check(room.apply(Seat::Guest, 'r').empty() && room.apply(Seat::Host, 'r').empty());
        check(room.apply(Seat::Host, 's').empty() && host.start(room));
        deliver();
        check(host.local().view() && guest.local().view());
    };
    start();
    check(guest.local().endTurn() && !guest.local().endTurn());
    guest.pump();
    check(toHost.size() == 1 && host.local().endTurn());
    host.pump();
    const auto delayed = toGuest.at(0);
    const auto old = toHost.at(0);
    host.receive(old);
    host.receive(old);
    deliver();
    check(refreshes == 1 && !guest.local().waiting() && !guest.local().view()->ended);
    check(guest.local().view()->version == 2 && guest.local().endTurn());
    guest.pump();
    host.receive(toHost.at(1));
    host.receive(toHost.at(1));
    deliver();
    check(host.local().view()->round == 2 && guest.local().view()->version == 3);
    host.leave();
    guest.leave();
    room.returnToLobby();
    start();
    host.receive(old);
    guest.receive(delayed);
    deliver();
    check(host.local().view()->version == 1 && guest.local().view()->battleId == 2);
    check(guest.local().view()->version == 1 && refreshes == 1);

    // The scene (not BattleLink) owns the sessions, recreated on every rematch.
    std::optional<app::BattleSession> a, b;
    int hostUpdates = 0;
    auto accept = [](app::BattleSession& session, app::Id id, const app::Update& u) {
        check(session.view() ? session.receive(u) : session.enter(id, u));
    };
    BattleLink server(true, [&](auto line){ toGuest.push_back(line); },
                      [&](app::Id id, const app::Update& u){ ++hostUpdates; accept(*a, id, u); });
    BattleLink client(false, [&](auto line){ toHost.push_back(line); },
                      [&](app::Id id, const app::Update& u){ accept(*b, id, u); });
    auto sync = [&] {
        for (const auto& line : toGuest) client.receive(line);
        toGuest.clear();
        client.pump();
    };
    std::string previous;
    for (int round = 1; round <= 2; ++round) {
        room.returnToLobby();
        check(room.apply(Seat::Guest, 'r').empty() && room.apply(Seat::Host, 'r').empty());
        check(room.apply(Seat::Host, 's').empty());
        a.emplace(1, [&](app::Request r){ server.submit(r); }, [](auto&){});
        b.emplace(2, [&](app::Request r){ client.submit(r); }, [](auto&){});
        check(server.start(room));
        server.pump();
        sync();
        if (!previous.empty()) {
            server.receive(previous);
            server.pump();
            check(toGuest.empty() && b->view()->version == 1);
        }
        for (int step = 1; step <= 2; ++step) {
            const auto& c = b->view()->hand.front();
            check(b->play(c.card.instance, c.choices.empty() ? std::nullopt :
                          std::optional<battle::Actor>{c.choices.front()}));
            check(!b->endTurn());
            toHost.clear();
            client.pump();
            check(toHost.size() == 1);
            const auto& line = toHost.front();
            auto request = decodeRequest(line.substr(5)).value();
            check(request.requestId == step && request.battleId == round);
            server.receive(line);
            server.pump();
            check(toGuest.size() == 1);
            const auto receipt = toGuest.front();
            sync();
            check(!b->waiting() && b->view()->version == step + 1);
            check(a->view()->version == b->view()->version);
            const int delivered = hostUpdates;
            server.receive(line);
            server.pump();
            check(toGuest.size() == 1 && toGuest.front() == receipt && hostUpdates == delivered);
            toGuest.clear();
            auto conflict = [&](app::Request changed) {
                server.receive("PLAY " + encode(changed));
                server.pump();
                check(toGuest.size() == 1 && hostUpdates == delivered);
                const auto u = decodeUpdate(toGuest.front().substr(7)).value();
                check(u.reselect && u.reply.events.empty() && u.recipient == 2);
                const auto& v = u.reply.state.value();
                check(v.version == b->view()->version && v.energy == b->view()->energy &&
                      v.enemy.health == b->view()->enemy.health);
                toGuest.clear();
            };
            auto changed = request;
            ++changed.expectedVersion;
            conflict(changed);
            changed = request;
            ++changed.card->instance;
            conflict(changed);
            changed = request;
            changed.card->target = battle::Actor{battle::Kind::Player, 1};
            conflict(changed);
            previous = line;
        }
        server.leave();
        client.leave();
    }

    // A rejected play keeps the version and lets the same player act again.
    toHost.clear();
    toGuest.clear();
    room.returnToLobby();
    check(room.apply(Seat::Guest, 'r').empty() && room.apply(Seat::Host, 'r').empty());
    check(room.apply(Seat::Host, 's').empty());
    a.emplace(1, [&](app::Request r){ server.submit(r); }, [](auto&){});
    b.emplace(2, [&](app::Request r){ client.submit(r); }, [](auto&){});
    check(server.start(room));
    server.pump();
    sync();
    {
        const auto& probe = b->view()->hand.front();
        const auto invalidTarget = probe.choices.empty()
            ? b->view()->enemy.actor
            : b->view()->player.actor;
        check(b->play(probe.card.instance, invalidTarget));
        toHost.clear();
        client.pump();
        check(toHost.size() == 1);
        server.receive(toHost.front());
        server.pump();
        check(toGuest.size() == 1);
        const auto rejected = decodeUpdate(toGuest.front().substr(7)).value();
        check(rejected.reply.error == battle::Error::InvalidTarget &&
              !rejected.reply.state && rejected.reply.events.empty() && !rejected.reply.result);
        sync();
        check(!b->waiting() && b->view()->version == 1 && a->view()->version == 1);

        check(b->endTurn());
        toHost.clear();
        client.pump();
        check(toHost.size() == 1);
        const auto retry = decodeRequest(toHost.front().substr(5)).value();
        check(retry.requestId == 2 && retry.expectedVersion == 1 && !retry.card);
        server.receive(toHost.front());
        server.pump();
        sync();
        check(!b->waiting() && b->view()->version == 2 && a->view()->version == 2);
    }
    server.leave();
    client.leave();
}
