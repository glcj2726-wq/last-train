#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace net
{
    enum class LinkType { Wifi, Ethernet, Other };
    struct LanAddress
    {
        std::string ip;
        LinkType link;
        bool connected, hardware, preferred, gateway;
        std::uint32_t metric;
    };

    // Display hints only. The listener still binds to all interfaces.
    std::vector<LanAddress> selectLanAddresses(std::vector<LanAddress> candidates);
    std::vector<LanAddress> localAddresses(); // Call while a Peer owns Winsock.

    // One host/guest connection. Drive pollLine regularly, even while waiting for input.
    class Peer
    {
    public:
        Peer();
        ~Peer();
        Peer(const Peer &) = delete;
        Peer &operator=(const Peer &) = delete;

        void listenOn(unsigned short port);
        unsigned short port() const;
        bool acceptNext();
        void connectTo(const std::string &ipv4, unsigned short port,
                       const std::atomic_bool* cancelled = nullptr);
        bool connected() const;
        void disconnect();

        // One printable ASCII message (1..16384 bytes), without the LF terminator.
        void sendLine(const std::string &line);
        bool pollLine(std::string &line);

    private:
        void flush();

        // Keep Windows headers out of consumers of this file.
        static constexpr std::uintptr_t invalid = ~std::uintptr_t{0};
        std::uintptr_t listener = invalid;
        std::uintptr_t peer = invalid;
        std::string incoming;
        std::string outgoing;
    };
}
