#pragma once
#include "room.h"
#include <algorithm>
#include <functional>
#include <vector>

namespace cocos2d { class Scene; }

namespace net {
struct LobbyView {
    bool connected = false, host = false, full = false, busy = false;
    Player local{}, other{};
    std::string address, message;
    std::vector<std::string> hostAddresses;
    std::size_t addressIndex = 0;

    void updateHostAddresses(std::vector<std::string> fresh, bool cycle = false) {
        // Match the selected address, not its old position in the sorted list.
        std::size_t index = 0;
        if (addressIndex < hostAddresses.size()) {
            const auto it = std::find(fresh.begin(), fresh.end(), hostAddresses[addressIndex]);
            if (it != fresh.end()) {
                index = static_cast<std::size_t>(it - fresh.begin());
                if (cycle) index = (index + 1) % fresh.size();
            }
        }
        hostAddresses.swap(fresh);
        addressIndex = index;
    }
};

using LobbyClick = std::function<void(char, std::string)>;
cocos2d::Scene* createLobbyScene(const LobbyView& view, LobbyClick click);
}
