#include "network_fixture.h"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include "network/tcp.h"
#include "network/lobby_scene.h"
#include <thread>
#include <atomic>
#include <chrono>
#endif

namespace
{
    using namespace net;
    constexpr Seat H = Seat::Host, G = Seat::Guest;
    void check(bool ok, const char *label)
    {
        if (!ok)
            throw std::runtime_error(label);
    }
    void lobby()
    {
        Room room;
        check(!room.apply(H, 's').empty() && !room.apply(G, '1').empty(), "missing guest");
        check(room.join() && !room.join(), "two seats");
        check(!room.apply(H, 'r').empty(), "need role");
        check(room.apply(H, '2').empty() && room.apply(H, 'r').empty(), "host ready");
        check(room.apply(G, '2') == "role-taken", "exclusive");
        check(room.apply(H, '1').empty() && !room.player(H).ready, "change resets");
        room.apply(G, '2');
        room.apply(G, 'r');
        check(room.apply(H, 's') == "not-ready", "both ready");
        room.apply(H, 'r');
        check(room.apply(G, 's') == "host-only" && room.apply(H, 's').empty(), "host starts");
        room.leave();
        check(!room.playing() && !room.full() && !room.player(H).ready && room.join(), "replacement");
    }
    void sync()
    {
        demo::Match m;
        m.room.join();
        m.session.guestJoined();
        Number n = 0;
        auto act = [&](Seat seat, char key) {
            auto result = m.submit(seat, {m.session.game(), ++n, m.session.version(), key});
            check(result.changed, "action rejected");
        };
        act(H, '1');
        act(G, '2');
        act(H, 'r');
        act(G, 'r');
        act(H, 's');
        auto start = m.snapshot(H);
        demo::View view;
        check(start.find("XXX") != std::string::npos && start.find("YYY") == std::string::npos &&
                  m.snapshot(G).find("XXX") == std::string::npos,
              "personal view");
        Request hit{1, ++n, m.session.version(), 'a'};
        check(Request::parse(hit.encode()).has_value() && !Request::parse(hit.encode() + " host") &&
                  !Request::parse("DO -1 1 2 a"),
              "protocol");
        auto accepted = m.submit(G, hit);
        auto retry = m.submit(G, hit);
        check(accepted.changed && !retry.changed && retry.status == "ok" &&
                  retry.version == accepted.version && m.hp == 90,
              "retry");
        auto conflict = hit;
        conflict.key = 'e';
        check(m.submit(G, conflict).status == "id-conflict", "id reuse");
        check(m.submit(H, hit).status == "stale" && m.hp == 90, "concurrent");
        check(view.update(m.snapshot(H)) && !view.update(start), "old snapshot");
        act(H, 'e');
        check(m.submit(H, {1, ++n, m.session.version(), 'a'}).status == "already-ended", "ended");
        act(G, 'a');
        act(G, 'e');
        check(m.round == 2, "one advance");
        while (m.hp)
        {
            for (auto seat : {H, G})
            {
                while (m.hp && m.turns[static_cast<unsigned>(seat)].energy)
                    act(seat, 'a');
                if (m.hp)
                    act(seat, 'e');
            }
        }
        act(H, 'b');
        act(H, 'r');
        act(G, 'r');
        act(H, 's');
        check(m.session.game() == 2 && m.hp == 100 && m.round == 1, "restart");
        check(m.submit(G, {1, ++n, m.session.version(), 'a'}).status == "wrong-game", "old game");
    }
#ifdef _WIN32
    std::string receive(Peer &peer)
    {
        std::string line;
        for (int i = 0; i < 1000; ++i)
        {
            if (peer.pollLine(line))
                return line;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        throw std::runtime_error("receive timeout");
    }
    void addresses()
    {
        Peer winsock;
        constexpr auto wifi = LinkType::Wifi, ethernet = LinkType::Ethernet;
        // Synthetic adapters only. Membership in 100.64/10 does not identify a VPN.
        std::vector<LanAddress> bad{
            {"100.70.0.1", LinkType::Other, true, false, true, true, 1},
            {"172.18.0.1", ethernet, true, false, true, true, 1},
            {"192.168.2.2", wifi, false, true, true, true, 1},
            {"192.168.2.3", ethernet, true, true, false, true, 1},
            {"127.0.0.1", ethernet, true, true, true, false, 1},
            {"169.254.42.1", wifi, true, true, true, false, 1},
            {"0.0.0.0", wifi, true, true, true, false, 1},
            {"224.0.0.1", wifi, true, true, true, true, 1},
            {"invalid", wifi, true, true, true, true, 1}
        };
        check(selectLanAddresses({}).empty() && selectLanAddresses(bad).empty(), "no LAN");
        bad.push_back({"10.0.0.7", ethernet, true, true, true, false, 1});
        check(selectLanAddresses(bad).size() == 1, "direct cable without gateway");
        bad.push_back({"100.72.1.2", wifi, true, true, true, true, 50});
        auto selected = selectLanAddresses(bad);
        check(selected.size() == 2 && selected[0].ip == "100.72.1.2", "physical campus Wi-Fi");
        bad.push_back({"192.168.2.9", ethernet, true, true, true, true, 10});
        bad.push_back(bad.back());
        selected = selectLanAddresses(bad);
        check(selected.size() == 3 && selected[0].ip == "192.168.2.9" &&
              selected[1].link == wifi && selected[2].ip == "10.0.0.7", "metric, alternate, duplicate");
    }

    void addressRefresh()
    {
        LobbyView view;
        view.updateHostAddresses({});
        check(view.hostAddresses.empty() && view.addressIndex == 0, "offline at creation");
        view.updateHostAddresses({"wifi"});
        check(view.hostAddresses.at(view.addressIndex) == "wifi", "online after refresh");
        view.updateHostAddresses({"wired", "wifi"});
        check(view.addressIndex == 1, "keep address despite reordering");
        view.updateHostAddresses({"wired", "wifi"}, true);
        check(view.addressIndex == 0, "cycle wraps");
        view.updateHostAddresses({"wired", "wifi"}, true);
        view.updateHostAddresses({"wifi", "wired"});
        check(view.hostAddresses.at(view.addressIndex) == "wifi", "keep manual choice");
        view.updateHostAddresses({"new", "wired"}, true);
        check(view.addressIndex == 0, "lost choice falls back to first even on cycle");
        view.updateHostAddresses({"new", "wired"}, true);
        view.updateHostAddresses({"other"});
        check(view.addressIndex == 0 && view.hostAddresses.at(0) == "other", "list shrank");
        view.updateHostAddresses({}, true);
        check(view.hostAddresses.empty() && view.addressIndex == 0, "lost all addresses");
    }

    void tcp()
    {
        Peer server, client, extra;
        server.listenOn(0);
        const std::atomic_bool cancelled{true};
        bool stopped = false;
        try
        {
            client.connectTo("127.0.0.1", server.port(), &cancelled);
        }
        catch (const std::runtime_error &)
        {
            stopped = true;
        }
        check(stopped && !client.connected(), "cancelled join");
        client.connectTo("127.0.0.1", server.port());
        check(server.acceptNext(), "accept");
        client.sendLine("JOIN 1");
        client.sendLine(std::string(512, 'x'));
        check(receive(server) == "JOIN 1" && receive(server) == std::string(512, 'x'), "framing");
        extra.connectTo("127.0.0.1", server.port());
        check(!server.acceptNext() && receive(extra) == "FULL", "full");
        server.sendLine("STATE 0 1 Lobby");
        check(receive(client) == "STATE 0 1 Lobby", "reply");
        client.disconnect();
        bool lost = false;
        try
        {
            receive(server);
        }
        catch (const std::runtime_error &e)
        {
            lost = std::string(e.what()) == "Peer disconnected";
        }
        check(lost, "disconnect");
        server.disconnect();
        client.connectTo("127.0.0.1", server.port());
        check(server.acceptNext(), "rejoin");
    }
#endif
}
int main(int argc, char **argv)
{
    try
    {
        if (argc != 2)
            return 1;
        std::string name = argv[1];
        if (name == "lobby")
            lobby();
        else if (name == "sync")
            sync();
#ifdef _WIN32
        else if (name == "addresses") {
            addresses();
            addressRefresh();
        }
        else if (name == "tcp")
            tcp();
#endif
        else
            return 1;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
