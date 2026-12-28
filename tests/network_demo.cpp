#include "network/battle_link.h"
#include "network/session.h"
#include <sstream>
#define NOMINMAX
#include <windows.h>
#include "network/tcp.h"
#include <chrono>
#include <conio.h>
#include <iostream>
#include <thread>
#include <stdexcept>

namespace
{
    using namespace net;
    using Clock = std::chrono::steady_clock;
    void show(const std::string &line)
    {
        std::cout << line << std::endl;
    }
    // A pipe lets the same executable run in a two-process input test.
    char input()
    {
        HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
        if (GetFileType(h) != FILE_TYPE_PIPE)
            return _kbhit() ? static_cast<char>(_getch()) : 0;
        DWORD available{}, count{};
        char key{};
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &available, nullptr)) return 'q';
        if (available && ReadFile(h, &key, 1, &count, nullptr)) return key;
        return 0;
    }
    void display(const app::Update& u)
    {
        if (u.reselect) show("Stale action - select again");
        if (!u.reply.state) {
            show("Rejected action " + std::to_string(static_cast<int>(u.reply.error)));
            return;
        }
        const auto& v = *u.reply.state;
        std::ostringstream out;
        out << "Battle " << v.battleId << " v" << v.version << " round=" << v.round
            << " train=" << v.train.health << " shield=" << v.train.shield
            << " enemy=" << v.enemy.health;
        for (const auto& p : v.players)
            out << " P" << p.unit.actor.id << "=" << p.unit.health << (p.ended ? "(ended)" : "");
        if (v.intent) out << " next=" << v.intent->damage << " to "
            << (v.intent->target.kind == battle::Kind::Train ? "train" :
                "P" + std::to_string(v.intent->target.id));
        out << " me=P" << u.recipient << " energy=" << v.energy << " hand=";
        int i = 0;
        for (const auto& c : v.hand) {
            out << " [" << ++i << " cost=" << c.cost;
            for (const auto& effect : c.effects) {
                const char* names[] = {"damage", "shield", "poison"};
                out << " " << names[static_cast<int>(effect.type)] << "=" << effect.amount;
                if (effect.recipient == battle::Recipient::Train) out << "(train)";
            }
            out << "]";
        }
        if (u.reply.result) {
            const auto& r = *u.reply.result;
            out << (r.outcome == battle::Outcome::Victory ? " Victory" : " Defeat");
            for (auto [id, hp] : r.healthByPlayer) out << " finalP" << id << "=" << hp;
        }
        show(out.str());
    }
    void act(BattleLink& link, char key)
    {
        auto& local = link.local();
        const auto& v = *local.view();
        if (local.waiting()) return show("Waiting for host");
        if (v.phase == battle::Phase::Finished) return show("Host: b to return");
        if (v.ended) return show("Waiting for teammate");
        if (key == 'e') local.endTurn();
        else if (key >= '1' && key <= '9' && unsigned(key-'1') < v.hand.size()) {
            const auto& c = v.hand[key-'1'];
            local.play(c.card.instance, c.choices.empty() ? std::nullopt :
                       std::optional<battle::Actor>{c.choices.front()});
        } else show("Select a card number or e");
    }
    void host(Peer &peer)
    {
        Room room;
        Session session;
        BattleLink link(true, [&](const auto& line){ peer.sendLine(line); }, display);
        Number id = 0;
        auto deadline = Clock::now();
        auto publish = [&]() {
            std::ostringstream out;
            out << "STATE " << session.game() << " " << session.version()
                << (room.playing() ? " Playing" : " Lobby");
            for (auto seat : {Seat::Host, Seat::Guest}) {
                const auto& p = room.player(seat);
                const char* roles[] = {"-", "Engineer", "Researcher"};
                out << (seat == Seat::Host ? " Host " : " Guest ")
                    << roles[static_cast<unsigned>(p.role)] << (p.ready ? " ready" : " idle");
            }
            show(out.str());
            if (room.full()) peer.sendLine(out.str());
        };
        auto handle = [&](Seat seat, Request r) {
            auto result = session.submit(seat, r, [&](char key) -> std::string {
                if (key == 'b' && seat == Seat::Host && link.local().view() &&
                    link.local().view()->phase == battle::Phase::Finished) {
                    room.returnToLobby();
                    link.leave();
                    return {};
                }
                auto error = room.apply(seat, key);
                if (error.empty() && key == 's' && !link.start(room)) {
                    room.returnToLobby();
                    return "invalid-setup";
                }
                return error;
            });
            auto ack = "ACK " + std::to_string(result.id) + " " + std::to_string(result.version) + " " +
                       result.status;
            if (seat == Seat::Guest)
                peer.sendLine(ack);
            else
                show(ack);
            publish();
        };
        show("Host port " + std::to_string(peer.port()));
        publish();
        while (true)
        {
            bool accepted = peer.acceptNext();
            if (accepted)
                deadline = Clock::now() + std::chrono::seconds(5);
            try
            {
                if (accepted) peer.sendLine("HELLO 2");
                std::string line;
                if (peer.pollLine(line))
                {
                    if (!room.full())
                    {
                        if (line != "JOIN 2")
                            throw std::runtime_error("Expected JOIN 2");
                        room.join();
                        session.guestJoined();
                        publish();
                    }
                    else if (line.rfind("PLAY ", 0) == 0) link.receive(line);
                    else
                    {
                        auto r = Request::parse(line);
                        if (!r)
                            throw std::runtime_error("Invalid command");
                        handle(Seat::Guest, *r);
                    }
                }
                if (peer.connected() && !room.full() && Clock::now() > deadline)
                    throw std::runtime_error("Join timeout");
                link.pump();
                if (char key = input())
                {
                    if (key == 'q')
                        return;
                    if (room.playing() && key != 'b') {
                        act(link, key);
                        link.pump();
                    }
                    else handle(Seat::Host, {session.game(), ++id, session.version(), key});
                }
            }
            catch (const std::runtime_error &error)
            {
                show(error.what());
                peer.disconnect();
                if (room.full())
                {
                    link.leave();
                    room.leave();
                    session.guestLeft();
                    publish();
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    void guest(Peer &peer)
    {
        BattleLink link(false, [&](const auto& line){ peer.sendLine(line); }, display);
        Number id = 0, game = 0, version = 0;
        bool pending = false, acknowledged = false;
        while (true)
        {
            std::string line;
            if (peer.pollLine(line)) {
                if (line == "FULL") throw std::runtime_error("Room full");
                if (line == "HELLO 2") peer.sendLine("JOIN 2");
                else if (line.rfind("ACK ", 0) == 0) {
                    acknowledged = true;
                    show(line);
                } else if (line.rfind("STATE ", 0) == 0) {
                    std::istringstream in(line);
                    std::string tag, phase;
                    if (!(in >> tag >> game >> version >> phase)) throw std::runtime_error("Invalid room");
                    if (phase == "Lobby") link.leave();
                    if (acknowledged) pending = acknowledged = false;
                    show(line);
                } else link.receive(line);
            }
            link.pump();
            if (char key = input()) {
                if (key == 'q') return;
                if (link.local().view()) act(link, key);
                else if (!pending && version) {
                    peer.sendLine(Request{game, ++id, version, key}.encode());
                    pending = true;
                } else show("Waiting for host");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}
int main(int argc, char **argv)
{
    try
    {
        if (argc < 2 || argc > 3 ||
            (std::string(argv[1]) == "host" ? argc != 2 : std::string(argv[1]) != "join" || argc != 3))
        {
            show("network_demo host | network_demo join <IPv4>");
            return 1;
        }
        Peer peer;
        show("1 Engineer  2 Researcher  0 Clear  r Ready/Cancel  s Start (host)");
        show("1-9 Play card  e End turn  b Return after battle (host)  q Quit");
        if (argc == 2)
        {
            peer.listenOn(28888);
            host(peer);
        }
        else
        {
            peer.connectTo(argv[2], 28888);
            guest(peer);
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
