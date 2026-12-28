#pragma once
#include "network/session.h"
#include <sstream>

namespace demo
{
    using namespace net;
    struct Turn
    {
        int energy = 3;
        bool ended = false;
    };
    struct Match
    {
        Room room;
        Session session;
        Turn turns[2];
        int round = 1, hp = 100;

        std::string apply(Seat seat, char key)
        {
            if (!room.playing())
            {
                auto error = room.apply(seat, key);
                if (error.empty() && room.playing())
                {
                    hp = 100;
                    round = 1;
                    turns[0] = turns[1] = Turn{};
                }
                return error;
            }
            if (hp == 0)
            {
                if (key != 'b' || seat != Seat::Host)
                    return "host-b-to-return";
                room.returnToLobby();
                return {};
            }
            auto &turn = turns[static_cast<unsigned>(seat)];
            if (turn.ended)
                return "already-ended";
            if (key == 'a')
            {
                if (!turn.energy)
                    return "no-energy";
                --turn.energy;
                hp -= 10;
            }
            else if (key == 'e')
            {
                turn.ended = true;
                if (turns[0].ended && turns[1].ended)
                {
                    ++round;
                    turns[0] = turns[1] = Turn{};
                }
            }
            else
                return "use-a-or-e";
            return {};
        }

        Reply submit(Seat seat, Request r)
        {
            return session.submit(seat, r, [&](char key) { return apply(seat, key); });
        }

        std::string snapshot(Seat viewer) const
        {
            std::ostringstream out;
            out << "STATE " << session.game() << " " << session.version() << " ";
            out << (room.playing() ? (hp ? "Battle" : "Victory") : "Lobby");
            if (room.playing())
                out << " round=" << round << " HP=" << hp;
            for (auto seat : {Seat::Host, Seat::Guest})
            {
                out << (seat == Seat::Host ? " | Host " : " | Guest ");
                if (seat == Seat::Guest && !room.full())
                {
                    out << "waiting";
                    continue;
                }
                const auto &p = room.player(seat);
                const char *roles[] = {"-", "Engineer", "Researcher"};
                out << roles[static_cast<unsigned>(p.role)];
                if (!room.playing())
                    out << (p.ready ? " ready" : " idle");
                else
                {
                    const auto &t = turns[static_cast<unsigned>(seat)];
                    out << " energy=" << t.energy << (t.ended ? " ended" : "");
                    if (seat == viewer)
                        out << " hand=" << std::string(t.energy, seat == Seat::Host ? 'X' : 'Y');
                }
            }
            return out.str();
        }
    };
    struct View
    {
        Number game = 0, version = 0;
        bool update(const std::string &line)
        {
            std::istringstream in(line);
            std::string tag;
            Number g, v;
            if (!(in >> tag >> g >> v) || tag != "STATE" || g < game || v <= version)
                return false;
            game = g;
            version = v;
            return true;
        }
    };
}
