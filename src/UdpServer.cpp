#include "UdpServer.hpp"

#include <iostream>

namespace net {

UdpServer::UdpServer(std::uint16_t port, ThreadPool& pool)
    : port_(port), pool_(pool) {}

UdpServer::~UdpServer() {
    stop();
}

bool UdpServer::start() {
    if (running_.load()) {
        return true;
    }

    SocketHandle rawSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (rawSock == kInvalidSocket) {
        std::cerr << "[UDP] socket() failed: error " << lastSocketError() << "\n";
        return false;
    }

    ScopedSocket sock(rawSock);
    setReuseAddr(sock.get());
    setRecvTimeout(sock.get(), 500);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (bind(sock.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "[UDP] bind() on port " << port_ << " failed: error " << lastSocketError() << "\n";
        return false;
    }

    udpSock_ = std::move(sock);
    running_.store(true);
    recvThread_ = std::thread(&UdpServer::receiveLoop, this);
    std::cout << "[UDP] Datagram server listening on port " << port_ << "\n";
    return true;
}

void UdpServer::stop() {
    if (!running_.exchange(false)) {
        return;
    }

    udpSock_.reset();
    if (recvThread_.joinable()) {
        recvThread_.join();
    }
    std::cout << "[UDP] Server stopped cleanly.\n";
}

UdpStats UdpServer::getStats() const {
    return UdpStats{
        datagramsReceived_.load(),
        datagramsSent_.load(),
        malformedDatagrams_.load()
    };
}

void UdpServer::receiveLoop() {
    std::uint8_t buf[2048];

    while (running_.load()) {
        sockaddr_in clientAddr{};
        SocketLen addrLen = sizeof(clientAddr);
        const int n = recvfrom(
            udpSock_.get(),
            reinterpret_cast<char*>(buf),
            sizeof(buf),
            0,
            reinterpret_cast<sockaddr*>(&clientAddr),
            &addrLen
        );

        if (n <= 0) {
            continue;
        }

        datagramsReceived_.fetch_add(1);
        std::vector<std::uint8_t> dgram(buf, buf + n);

        pool_.enqueue([this, dgram = std::move(dgram), clientAddr]() mutable {
            handleDatagram(std::move(dgram), clientAddr);
        });
    }
}

void UdpServer::handleDatagram(std::vector<std::uint8_t> data, sockaddr_in clientAddr) {
    Packet req;
    if (decodePacket(data, req) != DecodeStatus::OK) {
        malformedDatagrams_.fetch_add(1);
        return;
    }

    Packet resp;
    if (req.type == MessageType::PING) {
        resp = Packet{MessageType::PONG, "UDP_PONG"};
    } else if (req.type == MessageType::TELEMETRY) {
        resp = Packet{MessageType::ECHO_RESP, "UDP_TELEMETRY_OK:" + req.payload};
    } else {
        resp = Packet{MessageType::ECHO_RESP, req.payload};
    }

    auto encoded = encodePacket(resp);
    const int sent = sendto(
        udpSock_.get(),
        reinterpret_cast<const char*>(encoded.data()),
        static_cast<int>(encoded.size()),
        0,
        reinterpret_cast<const sockaddr*>(&clientAddr),
        sizeof(clientAddr)
    );

    if (sent > 0) {
        datagramsSent_.fetch_add(1);
    }
}

} // namespace net
