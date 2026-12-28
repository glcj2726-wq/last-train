#pragma once
#include "room.h"
#include "app/battle_session.h"
#include <deque>
#include <map>

namespace net {
// Run on the game thread. Both local and remote requests are queued until pump().
class BattleLink {
public:
    using Send = std::function<void(const std::string&)>;
    using Deliver = std::function<void(app::Id confirmedBattle, const app::Update&)>;
    // The console owns a session here. The graphical scene owns its own instead.
    BattleLink(bool host, Send send, app::BattleSession::Notify notify);
    BattleLink(bool host, Send send, Deliver deliver);
    BattleLink(const BattleLink&) = delete;
    BattleLink& operator=(const BattleLink&) = delete;
    bool start(const Room& room);
    void submit(app::Request request);
    void receive(const std::string& line);
    void pump();
    void leave();
    app::BattleSession& local() { return endpoint.value(); }
private:
    struct Record {
        app::Request request;
        app::Update receipt;
    };
    void apply(app::Id player, const app::Request& request);
    Send send;
    Deliver deliver;
    std::deque<std::pair<app::Id, app::Request>> requests;
    std::deque<app::Update> updates;
    std::unique_ptr<app::BattleHost> game;
    std::optional<app::BattleSession> endpoint;
    std::map<app::Number, Record> history[2];
    app::Id confirmed = 0;
};
}
