#include "TcpServer.hpp"

#include <cstring>
#include <iostream>
#include <sstream>
#include <vector>

namespace net {

TcpServer::TcpServer(std::uint16_t port, ThreadPool& pool)
    : port_(port), pool_(pool) {}

TcpServer::~TcpServer() {
    stop();
}

bool TcpServer::start() {
    if (running_.load()) {
        return true;
    }

    SocketHandle rawSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (rawSock == kInvalidSocket) {
        std::cerr << "[TCP] socket() failed: error " << lastSocketError() << "\n";
        return false;
    }

    ScopedSocket sock(rawSock);
    setReuseAddr(sock.get());
    setRecvTimeout(sock.get(), 500); // Wake accept loop periodically for clean shutdown

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (bind(sock.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "[TCP] bind() on port " << port_ << " failed: error " << lastSocketError() << "\n";
        return false;
    }

    if (listen(sock.get(), 128) != 0) {
        std::cerr << "[TCP] listen() failed: error " << lastSocketError() << "\n";
        return false;
    }

    listenSock_ = std::move(sock);
    running_.store(true);
    acceptThread_ = std::thread(&TcpServer::acceptLoop, this);
    std::cout << "[TCP] Server listening on port " << port_ << " (workers=" << pool_.workerCount() << ")\n";
    return true;
}

void TcpServer::stop() {
    if (!running_.exchange(false)) {
        return;
    }

    listenSock_.reset();
    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }
    std::cout << "[TCP] Server stopped cleanly.\n";
}

ServerStats TcpServer::getStats() const {
    return ServerStats{
        totalConnections_.load(),
        activeConnections_.load(),
        packetsProcessed_.load(),
        crcErrors_.load(),
        bytesReceived_.load(),
        bytesSent_.load()
    };
}

void TcpServer::acceptLoop() {
    while (running_.load()) {
        sockaddr_in clientAddr{};
        SocketLen addrLen = sizeof(clientAddr);
        SocketHandle clientSock = accept(listenSock_.get(), reinterpret_cast<sockaddr*>(&clientAddr), &addrLen);

        if (clientSock == kInvalidSocket) {
            continue; // Either SO_RCVTIMEO timeout or socket closed during stop()
        }

        char ipBuf[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &clientAddr.sin_addr, ipBuf, sizeof(ipBuf));
        std::string peer = std::string(ipBuf) + ":" + std::to_string(ntohs(clientAddr.sin_port));

        totalConnections_.fetch_add(1);
        activeConnections_.fetch_add(1);

        pool_.enqueue([this, clientSock, peer]() {
            handleClient(clientSock, peer);
        });
    }
}

void TcpServer::handleClient(SocketHandle clientSock, std::string clientAddr) {
    ScopedSocket scopedClient(clientSock);
    setRecvTimeout(scopedClient.get(), 5000);

    std::vector<std::uint8_t> rxBuffer;
    rxBuffer.reserve(4096);
    std::uint8_t chunk[2048];

    while (running_.load()) {
        const int n = recv(scopedClient.get(), reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
        if (n > 0) {
            bytesReceived_.fetch_add(static_cast<std::uint64_t>(n));
            rxBuffer.insert(rxBuffer.end(), chunk, chunk + n);

            while (true) {
                Packet req;
                DecodeStatus status = decodePacket(rxBuffer, req);

                if (status == DecodeStatus::INCOMPLETE) {
                    break;
                }

                if (status != DecodeStatus::OK) {
                    if (status == DecodeStatus::CRC_MISMATCH) {
                        crcErrors_.fetch_add(1);
                    }
                    Packet errPkt{MessageType::ERR_FRAME, "Protocol framing or CRC32 error"};
                    auto encoded = encodePacket(errPkt);
                    sendAll(scopedClient.get(), encoded.data(), encoded.size());
                    rxBuffer.clear();
                    break;
                }

                packetsProcessed_.fetch_add(1);
                Packet resp = processPacket(req);
                auto encoded = encodePacket(resp);
                if (!sendAll(scopedClient.get(), encoded.data(), encoded.size())) {
                    activeConnections_.fetch_sub(1);
                    return;
                }
            }
        } else if (n == 0) {
            break; // Peer disconnected gracefully
        } else {
            // Timeout or connection reset
            break;
        }
    }

    (void)clientAddr;
    activeConnections_.fetch_sub(1);
}

Packet TcpServer::processPacket(const Packet& req) {
    switch (req.type) {
        case MessageType::PING:
            return Packet{MessageType::PONG, "PONG"};
        case MessageType::ECHO_REQ:
            return Packet{MessageType::ECHO_RESP, req.payload};
        case MessageType::TELEMETRY:
            return Packet{MessageType::ECHO_RESP, "ACK_TELEMETRY:" + req.payload};
        case MessageType::STATS_REQ: {
            std::ostringstream oss;
            oss << "total_conn=" << totalConnections_.load()
                << ";active_conn=" << activeConnections_.load()
                << ";packets=" << packetsProcessed_.load()
                << ";crc_errors=" << crcErrors_.load()
                << ";rx_bytes=" << bytesReceived_.load()
                << ";tx_bytes=" << bytesSent_.load();
            return Packet{MessageType::STATS_RSP, oss.str()};
        }
        default:
            return Packet{MessageType::ERR_FRAME, "Unsupported message type"};
    }
}

bool TcpServer::sendAll(SocketHandle sock, const std::uint8_t* data, std::size_t len) {
    std::size_t totalSent = 0;
    while (totalSent < len) {
        const int sent = send(
            sock,
            reinterpret_cast<const char*>(data + totalSent),
            static_cast<int>(len - totalSent),
            0
        );
        if (sent <= 0) {
            return false;
        }
        totalSent += static_cast<std::size_t>(sent);
        bytesSent_.fetch_add(static_cast<std::uint64_t>(sent));
    }
    return true;
}

} // namespace net
