#include "tcp.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace
{
    constexpr std::size_t maxLine = 16384;
    constexpr std::size_t maxQueue = 64 * 1024;

    void check(int result, const char *operation)
    {
        if (result == SOCKET_ERROR)
        {
            const int error = WSAGetLastError();
            throw std::runtime_error(std::string(operation) + ": " + std::to_string(error));
        }
    }

    void validate(const std::string &line)
    {
        if (line.empty() || line.size() > maxLine)
            throw std::runtime_error("Invalid message length");
        for (unsigned char c : line)
        {
            if (c < 32 || c > 126)
                throw std::runtime_error("Expected printable ASCII");
        }
    }

    struct PendingSocket
    {
        SOCKET handle = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        PendingSocket()
        {
            if (handle == INVALID_SOCKET)
                throw std::runtime_error("Cannot create TCP socket");
        }

        ~PendingSocket()
        {
            if (handle != INVALID_SOCKET)
                closesocket(handle);
        }

        SOCKET release()
        {
            SOCKET result = handle;
            handle = INVALID_SOCKET;
            return result;
        }

        void nonblocking()
        {
            u_long enabled = 1;
            check(ioctlsocket(handle, FIONBIO, &enabled), "ioctlsocket");
        }
    };
}

namespace net
{
    std::vector<LanAddress> selectLanAddresses(std::vector<LanAddress> candidates)
    {
        auto unsuitable = [](const LanAddress& item) {
            if (!item.connected || !item.hardware || !item.preferred || item.link == LinkType::Other)
                return true;
            IN_ADDR address{};
            if (InetPtonA(AF_INET, item.ip.c_str(), &address) != 1) return true;
            const auto bytes = address.S_un.S_un_b;
            // Campus Wi-Fi can use shared space (100.64/10). Identify tunnels by
            // interface, never by rejecting an entire shared or private prefix.
            return !bytes.s_b1 || bytes.s_b1 == 127 || bytes.s_b1 >= 224 ||
                   (bytes.s_b1 == 169 && bytes.s_b2 == 254);
        };
        candidates.erase(std::remove_if(candidates.begin(), candidates.end(), unsuitable), candidates.end());
        std::sort(candidates.begin(), candidates.end(), [](const LanAddress& a, const LanAddress& b) {
            if (a.gateway != b.gateway) return a.gateway;
            if (a.metric != b.metric) return a.metric < b.metric;
            return a.ip < b.ip;
        });
        std::vector<LanAddress> result;
        for (const auto& item : candidates)
            if (std::none_of(result.begin(), result.end(), [&](const LanAddress& x){ return x.ip == item.ip; }))
                result.push_back(item);
        return result;
    }

    std::vector<LanAddress> localAddresses()
    {
        // Adapter enumeration can change size between calls. Failure should not
        // stop the server or advertise localhost as an address for another PC.
        ULONG size = 15 * 1024;
        std::vector<unsigned char> buffer;
        IP_ADAPTER_ADDRESSES* first = nullptr;
        for (int attempt = 0; attempt < 3; ++attempt) {
            buffer.resize(size);
            first = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
            const auto status = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS |
                GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_ANYCAST,
                nullptr, first, &size);
            if (status == NO_ERROR) break;
            if (status != ERROR_BUFFER_OVERFLOW || attempt == 2) return {};
        }
        std::vector<LanAddress> candidates;
        for (auto* a = first; a; a = a->Next) {
            const auto link = a->IfType == IF_TYPE_IEEE80211 ? LinkType::Wifi :
                              a->IfType == IF_TYPE_ETHERNET_CSMACD ? LinkType::Ethernet : LinkType::Other;
            if (link == LinkType::Other || !a->Ipv4Enabled) continue;
            MIB_IF_ROW2 row{};
            row.InterfaceLuid = a->Luid;
            if (GetIfEntry2(&row) != NO_ERROR) continue;
            const bool connected = a->OperStatus == IfOperStatusUp &&
                                   row.MediaConnectState != MediaConnectStateDisconnected;
            const bool physical = row.InterfaceAndOperStatusFlags.HardwareInterface != 0;
            for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
                const auto* addr = u->Address.lpSockaddr;
                if (!addr || addr->sa_family != AF_INET) continue;
                const auto* ip = &reinterpret_cast<const sockaddr_in*>(addr)->sin_addr;
                char text[INET_ADDRSTRLEN]{};
                if (InetNtopA(AF_INET, ip, text, sizeof(text)))
                    candidates.push_back({text, link, connected, physical, u->DadState == IpDadStatePreferred,
                                          a->FirstGatewayAddress != nullptr, a->Ipv4Metric});
            }
        }
        return selectLanAddresses(std::move(candidates));
    }

    Peer::Peer()
    {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
            throw std::runtime_error("Cannot start Winsock");
    }

    Peer::~Peer()
    {
        disconnect();
        if (listener != invalid)
            closesocket(listener);
        WSACleanup();
    }

    void Peer::listenOn(unsigned short number)
    {
        if (listener != invalid || connected())
            throw std::runtime_error("Already active");

        PendingSocket server;
        server.nonblocking();
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(number);
        address.sin_addr.s_addr = INADDR_ANY;
        check(bind(server.handle, reinterpret_cast<sockaddr *>(&address), sizeof(address)), "bind");
        check(listen(server.handle, SOMAXCONN), "listen");
        listener = server.release();
    }

    unsigned short Peer::port() const
    {
        sockaddr_in address{};
        int size = sizeof(address);
        check(getsockname(listener, reinterpret_cast<sockaddr *>(&address), &size), "getsockname");
        return ntohs(address.sin_port);
    }

    bool Peer::acceptNext()
    {
        // Winsock accepted sockets inherit the listener's nonblocking mode.
        SOCKET candidate = accept(listener, nullptr, nullptr);
        if (candidate == INVALID_SOCKET)
        {
            if (WSAGetLastError() == WSAEWOULDBLOCK)
                return false;
            throw std::runtime_error("Cannot accept connection");
        }
        if (connected())
        {
            send(candidate, "FULL\n", 5, 0);
            closesocket(candidate);
            return false;
        }
        peer = candidate;
        return true;
    }

    void Peer::connectTo(const std::string &ipv4, unsigned short number, const std::atomic_bool* cancelled)
    {
        if (listener != invalid || connected())
            throw std::runtime_error("Already active");

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(number);
        if (InetPtonA(AF_INET, ipv4.c_str(), &address.sin_addr) != 1)
            throw std::runtime_error("Invalid IPv4 address");

        if (cancelled && cancelled->load()) throw std::runtime_error("Cancelled");
        PendingSocket client;
        client.nonblocking();
        if (connect(client.handle, reinterpret_cast<sockaddr *>(&address), sizeof(address)) ==
            SOCKET_ERROR)
        {
            if (WSAGetLastError() != WSAEWOULDBLOCK)
                throw std::runtime_error("Cannot connect");

            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            for (;;) {
                if (cancelled && cancelled->load()) throw std::runtime_error("Cancelled");
                fd_set ready{};
                FD_SET(client.handle, &ready);
                fd_set failed = ready;
                timeval timeout{0, 50000};
                check(select(0, nullptr, &ready, &failed, &timeout), "select");
                if (FD_ISSET(client.handle, &failed))
                    throw std::runtime_error("Connection refused");
                if (FD_ISSET(client.handle, &ready)) break;
                if (std::chrono::steady_clock::now() >= until)
                    throw std::runtime_error("Connection timed out");
            }
        }
        peer = client.release();
    }

    bool Peer::connected() const
    {
        return peer != invalid;
    }

    void Peer::disconnect()
    {
        if (connected())
            closesocket(peer);
        peer = invalid;
        incoming.clear();
        outgoing.clear();
    }

    void Peer::sendLine(const std::string &line)
    {
        if (!connected())
            throw std::runtime_error("Not connected");
        validate(line);
        if (outgoing.size() + line.size() + 1 > maxQueue)
            throw std::runtime_error("Send queue full");

        outgoing += line;
        outgoing += '\n';
        flush();
    }

    void Peer::flush()
    {
        if (outgoing.empty())
            return;
        const int count = send(peer, outgoing.data(), static_cast<int>(outgoing.size()), 0);
        if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
            return;
        check(count, "send");
        outgoing.erase(0, count);
    }

    bool Peer::pollLine(std::string &line)
    {
        if (!connected())
            return false;
        flush();
        auto end = incoming.find('\n');
        if (end == std::string::npos)
        {
            char buffer[maxLine + 1];
            const int count = recv(peer, buffer, sizeof(buffer), 0);
            if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
                return false;
            check(count, "recv");
            if (count == 0)
                throw std::runtime_error("Peer disconnected");
            incoming.append(buffer, count);
            end = incoming.find('\n');
            if (end == std::string::npos)
            {
                if (incoming.size() > maxLine)
                    throw std::runtime_error("Message too long");
                return false;
            }
        }

        const auto message = incoming.substr(0, end);
        validate(message);
        incoming.erase(0, end + 1);
        line = message;
        return true;
    }
}
