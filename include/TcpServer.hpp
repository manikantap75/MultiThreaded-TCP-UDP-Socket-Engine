#pragma once

/**
 * @file TcpServer.hpp
 * @brief Multi-threaded TCP server using POSIX/Winsock sockets and ThreadPool.
 */

#include "PacketProtocol.hpp"
#include "SocketCompat.hpp"
#include "ThreadPool.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace net {

struct ServerStats {
    std::uint64_t totalConnections{0};
    std::uint64_t activeConnections{0};
    std::uint64_t packetsProcessed{0};
    std::uint64_t crcErrors{0};
    std::uint64_t bytesReceived{0};
    std::uint64_t bytesSent{0};
};

class TcpServer {
public:
    TcpServer(std::uint16_t port, ThreadPool& pool);
    ~TcpServer();

    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    bool start();
    void stop();

    bool isRunning() const { return running_.load(); }
    std::uint16_t port() const { return port_; }
    ServerStats getStats() const;

private:
    void acceptLoop();
    void handleClient(SocketHandle clientSock, std::string clientAddr);
    Packet processPacket(const Packet& req);
    bool sendAll(SocketHandle sock, const std::uint8_t* data, std::size_t len);

    std::uint16_t port_;
    ThreadPool& pool_;
    ScopedSocket listenSock_;
    std::thread acceptThread_;
    std::atomic<bool> running_{false};

    std::atomic<std::uint64_t> totalConnections_{0};
    std::atomic<std::uint64_t> activeConnections_{0};
    std::atomic<std::uint64_t> packetsProcessed_{0};
    std::atomic<std::uint64_t> crcErrors_{0};
    std::atomic<std::uint64_t> bytesReceived_{0};
    std::atomic<std::uint64_t> bytesSent_{0};
};

} // namespace net
