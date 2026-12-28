#include "game_room.h"
#include "battle_link.h"
#include "lobby_scene.h"
#include "tcp.h"
#include "app/battle_scene.h"
#include "app/menu_scene.h"
#include <atomic>
#include <chrono>
#include <future>
#include <utility>
#include <sstream>
#include <stdexcept>

namespace net {
namespace {
using Clock = std::chrono::steady_clock;
constexpr unsigned short port = 28888;
using Socket = std::unique_ptr<Peer>;

// Only the active lobby/battle scene drives this controller. No global timer
// survives a return to the menu. The worker owns only the address and cancel flag.
class GameRoom : public std::enable_shared_from_this<GameRoom> {
    LobbyView ui;
    Room room;
    Socket peer;
    std::shared_ptr<std::atomic_bool> cancelled;
    std::future<Socket> connecting;
    std::unique_ptr<BattleLink> link;
    SessionBattleScene* scene = nullptr;
    Clock::time_point deadline{};
    bool finished = false, pending = false, redraw = false;
    std::string target = "127.0.0.1";
    char action = 0;

    void follow(cocos2d::Scene* owner) {
        owner->schedule([self=shared_from_this()](float dt){ self->tick(dt); },
                        0.f, "network.room");
    }

    void cancelJoin() {
        if (cancelled) cancelled->store(true);
        connecting = {}; // Worker polls cancellation; no callback into this scene.
        cancelled.reset();
    }

    void reset(const std::string& message) {
        cancelJoin();
        scene = nullptr;
        link.reset();
        peer.reset();
        room = {};
        ui = {};
        ui.address = target;
        ui.message = message;
        finished = pending = false;
        redraw = true;
    }

    void attach() {
        link = std::make_unique<BattleLink>(ui.host,
            [this](const std::string& line){ peer->sendLine(line); },
            [this](app::Id id, const app::Update& u){
                if (!scene) {
                    scene = createSessionBattleScene(ui.host ? 1 : 2,
                        [this](app::Request r){ link->submit(r); },
                        [this]{ action = 'b'; });
                    if (!scene || !scene->enter(id, u)) throw std::runtime_error("opening");
                    follow(scene);
                    cocos2d::Director::getInstance()->replaceScene(scene);
                } else if (!scene->receive(u)) return;
                if (u.reply.result) finished = true;
            });
    }

    void refreshAddresses(bool cycle = false) {
        std::vector<std::string> labels;
        for (const auto& item : localAddresses()) {
            const char* label = item.link == LinkType::Wifi ? "Wi-Fi   " : "有线   ";
            labels.push_back(label + item.ip);
        }
        ui.updateHostAddresses(std::move(labels), cycle);
    }

    void back() {
        scene = nullptr;
        finished = pending = false;
        link->leave();
        room.returnToLobby();
        if (ui.host) refreshAddresses();
        redraw = true;
    }

    void publish() {
        ui.local = room.player(Seat::Host);
        ui.other = room.player(Seat::Guest);
        ui.full = room.full();
        redraw = true;
        if (!ui.full) return;
        std::ostringstream out;
        out << "ROOM " << int(ui.local.role) << ' ' << ui.local.ready << ' '
            << int(ui.other.role) << ' ' << ui.other.ready;
        peer->sendLine(out.str());
    }

    void command(Seat seat, char key) {
        if (key == 'b' && finished) {
            back();
            peer->sendLine("BACK");
            publish();
            return;
        }
        if (room.playing()) return;
        auto error = room.apply(seat, key);
        if (error.empty() && room.playing()) {
            if (link->start(room)) return;
            room.returnToLobby();
            error = "setup";
        }
        if (seat == Seat::Guest && !error.empty()) peer->sendLine("REJECT");
        ui.message = "";
        if (seat == Seat::Host && !error.empty()) {
            if (error == "role-taken") ui.message = "队友已选择该角色";
            else if (error == "choose-role") ui.message = "请先选择角色";
            else ui.message = "请等待双方准备就绪";
        }
        publish();
    }

    void hostMessage(const std::string& line) {
        if (!room.full()) {
            if (line != "JOIN 3") throw std::runtime_error("join");
            room.join();
            ui.message.clear();
            publish();
        } else if (line.size() == 5 && line.compare(0,4,"KEY ") == 0) {
            command(Seat::Guest, line.back());
        } else link->receive(line);
    }

    void guestMessage(const std::string& line) {
        if (line == "FULL") return reset("房间已满，请联系房主");
        if (line == "HELLO 3") return peer->sendLine("JOIN 3");
        if (line == "BACK") return back();
        if (line == "REJECT") {
            ui.message = "请检查选角，双方不能选择同一角色";
            return;
        }
        if (line.rfind("ROOM ", 0) == 0) {
            std::istringstream in(line.substr(5));
            unsigned a, b;
            if (!(in >> a >> ui.other.ready >> b >> ui.local.ready) || a > 2 || b > 2)
                throw std::runtime_error("state");
            ui.other.role = Role(a);
            ui.local.role = Role(b);
            if (!ui.connected) ui.message.clear();
            ui.connected = ui.full = redraw = true;
            ui.busy = pending = false;
        } else link->receive(line);
    }

    void input(char key) {
        if (key == 'x') {
            reset("");
            return;
        }
        if (ui.busy) return;
        if (key == 'i' || key == 'f') {
            // Host-only display actions. Do not modify the listener or send a room command.
            if (!ui.host) return;
            refreshAddresses(key == 'i');
            redraw = true;
            return;
        }
        ui.message.clear();
        if (!ui.connected) {
            if (key == 'h') {
                peer = std::make_unique<Peer>();
                peer->listenOn(port);
                refreshAddresses();
                ui.host = ui.connected = true;
                attach();
                publish();
            } else if (key == 'j') {
                ui.address = target;
                ui.busy = redraw = true;
                ui.message = "正在连接房主…";
                cancelled = std::make_shared<std::atomic_bool>(false);
                connecting = std::async(std::launch::async, [ip=target, stop=cancelled]{
                    auto client = std::make_unique<Peer>();
                    client->connectTo(ip, port, stop.get());
                    return client;
                });
            }
        } else if (ui.host) command(Seat::Host, key);
        else if (!pending || key == 'b') {
            peer->sendLine(std::string("KEY ") + key);
            pending = true;
        }
    }

    void network() {
        if (connecting.valid() && connecting.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            peer = connecting.get();
            cancelled.reset();
            attach();
            deadline = Clock::now() + std::chrono::seconds(5);
        }
        if (!peer) return;
        if (ui.host && peer->acceptNext()) {
            peer->sendLine("HELLO 3");
            deadline = Clock::now() + std::chrono::seconds(5);
        }
        if (peer->connected() && !ui.full && Clock::now() > deadline)
            throw std::runtime_error("timeout");
        std::string line;
        for (int i = 0; peer && i < 32 && peer->pollLine(line); ++i) {
            if (ui.host) hostMessage(line);
            else guestMessage(line);
            if (link) link->pump();
        }
        if (link) link->pump();
    }

public:
    cocos2d::Scene* lobby() {
        auto* lobby = createLobbyScene(ui, [this](char key, std::string address) {
            if (key == 'j') target = address;
            action = key;
        });
        if (lobby) follow(lobby);
        return lobby;
    }
    GameRoom() { ui.address = target; }
    ~GameRoom() { cancelJoin(); }

    void tick(float) {
        if (action == 'x' && !peer && !ui.busy) {
            action = 0;
            cocos2d::Director::getInstance()->replaceScene(createMenuScene());
            return;
        }
        try {
            if (action) input(std::exchange(action, 0));
            network();
        } catch (const std::exception&) {
            if (ui.host) {
                peer->disconnect();
                back();
                room.leave();
                ui.message = "连接已断开，等待队友重新加入";
                publish();
            } else if (ui.connected) reset("与房主的连接已断开");
            else if (ui.busy) reset("连接失败，请检查房主地址和网络");
            else reset("建房失败，请检查端口 28888 是否已占用");
        }
        if (redraw && !scene) cocos2d::Director::getInstance()->replaceScene(lobby());
        redraw = false;
    }
};
}

cocos2d::Scene* openRoom() {
    auto controller = std::make_shared<GameRoom>();
    return controller->lobby();
}
}
