#pragma once
#include "room.h"
#include <cstdint>
#include <functional>
#include <optional>

namespace net
{
    using Number = std::uint64_t;
    struct Request
    {
        Number game, id, version;
        char key;
        std::string encode() const;
        static std::optional<Request> parse(const std::string &line);
    };
    struct Reply
    {
        Number id, version;
        std::string status;
        bool changed;
    };
    class Session
    {
    public:
        Number game() const
        {
            return battle;
        }
        Number version() const
        {
            return current;
        }
        void guestJoined();
        void guestLeft();
        Reply submit(Seat seat, Request request, const std::function<std::string(char)> &apply);

    private:
        struct Record
        {
            Request last{};
            Reply reply{};
        };
        std::array<Record, 2> history{};
        Number battle = 0, current = 0;
    };
}
