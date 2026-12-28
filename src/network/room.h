#pragma once
#include <array>
#include <string>

namespace net
{
    enum class Seat
    {
        Host,
        Guest
    };
    enum class Role
    {
        Empty,
        Engineer,
        Researcher
    };
    struct Player
    {
        Role role = Role::Empty;
        bool ready = false;
    };
    class Room
    {
    public:
        bool join();
        void leave();
        bool full() const
        {
            return joined;
        }
        bool playing() const
        {
            return active;
        }
        const Player &player(Seat seat) const
        {
            return players.at(static_cast<unsigned>(seat));
        }
        std::string apply(Seat seat, char key);
        void returnToLobby();

    private:
        std::array<Player, 2> players{};
        bool joined = false;
        bool active = false;
    };
}
