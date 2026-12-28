#include "room.h"
namespace net
{
    bool Room::join()
    {
        if (joined)
            return false;
        joined = true;
        return true;
    }
    void Room::returnToLobby()
    {
        active = false;
        for (auto &p : players)
            p.ready = false;
    }
    void Room::leave()
    {
        joined = false;
        players[1] = {};
        returnToLobby();
    }
    std::string Room::apply(Seat seat, char key)
    {
        if (active)
            return "in-game";
        if (seat == Seat::Guest && !joined)
            return "no-guest";
        auto &self = players.at(static_cast<unsigned>(seat));
        const auto &other = player(seat == Seat::Host ? Seat::Guest : Seat::Host);
        if (key == '1' || key == '2' || key == '0')
        {
            auto role = key == '1' ? Role::Engineer : key == '2' ? Role::Researcher : Role::Empty;
            if (role != Role::Empty && role == other.role)
                return "role-taken";
            if (role == self.role)
                return "unchanged";
            self = {role, false};
        }
        else if (key == 'r')
        {
            if (self.role == Role::Empty)
                return "choose-role";
            self.ready = !self.ready;
        }
        else if (key == 's')
        {
            if (seat != Seat::Host)
                return "host-only";
            if (!joined || !self.ready || !other.ready)
                return "not-ready";
            active = true;
        }
        else
            return "unknown-command";
        return {};
    }
}
