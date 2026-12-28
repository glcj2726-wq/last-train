#include "session.h"
#include <sstream>

namespace net
{
    std::string Request::encode() const
    {
        return "DO " + std::to_string(game) + " " + std::to_string(id) + " " + std::to_string(version) +
               " " + key;
    }
    std::optional<Request> Request::parse(const std::string &line)
    {
        std::istringstream in(line);
        Request r{};
        std::string tag;
        if (!(in >> tag >> r.game >> r.id >> r.version >> r.key) || !r.id || r.encode() != line)
            return {};
        return r;
    }
    void Session::guestJoined()
    {
        history[1] = {};
        ++current;
    }
    void Session::guestLeft()
    {
        ++battle;
        ++current;
    }
    Reply Session::submit(Seat seat, Request r, const std::function<std::string(char)> &apply)
    {
        auto &record = history.at(static_cast<unsigned>(seat));
        if (!r.id || r.id < record.last.id)
            return {r.id, current, "old-request", false};
        if (r.id == record.last.id)
        {
            if (r.encode() != record.last.encode())
                return {r.id, current, "id-conflict", false};
            auto copy = record.reply;
            copy.changed = false;
            return copy;
        }
        std::string error;
        if (r.game != battle)
            error = "wrong-game";
        else if (r.version != current)
            error = "stale";
        else
            error = apply(r.key);
        if (error.empty())
        {
            ++current;
            if (r.key == 's')
                ++battle;
        }
        record.last = r;
        record.reply = {r.id, current, error.empty() ? "ok" : error, error.empty()};
        return record.reply;
    }
}
