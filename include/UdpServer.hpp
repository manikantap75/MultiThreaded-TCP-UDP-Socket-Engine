#pragma once

/**
 * @file UdpServer.hpp
 * @brief Concurrent UDP datagram server dispatching framed packets to ThreadPool.
 */

#include "PacketProtocol.hpp"
#include "SocketCompat.hpp"
#include "ThreadPool.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace net {

struct UdpStats {
    std::uint64_t datagramsReceived{0};
    std::uint64_t datagramsSent{0};
    std::uint64_t malformedDatagrams{0};
};

class UdpServer {
public:
    UdpServer(std::uint16_t port, ThreadPool& pool);
    ~UdpServer();

    UdpServer(const UdpServer&) = delete;
    UdpServer& operator=(const UdpServer&) = delete;

    bool start();
    void stop();

    bool isRunning() const { return running_.load(); }
    std::uint16_t port() const { return port_; }
    UdpStats getStats() const;

private:
    void receiveLoop();
    void handleDatagram(std::vector<std::uint8_t> data, sockaddr_in clientAddr);

    std::uint16_t port_;
    ThreadPool& pool_;
    ScopedSocket udpSock_;
    std::thread recvThread_;
    std::atomic<bool> running_{false};

    std::atomic<std::uint64_t> datagramsReceived_{0};
    std::atomic<std::uint64_t> datagramsSent_{0};
    std::atomic<std::uint64_t> malformedDatagrams_{0};
};

} // namespace net
