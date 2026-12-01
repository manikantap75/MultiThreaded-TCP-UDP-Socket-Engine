#include "PacketProtocol.hpp"
#include "SocketCompat.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

bool runTcpSession(const std::string& host, std::uint16_t port) {
    net::ScopedSocket sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!sock.valid()) return false;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        std::cerr << "[Client] Invalid IP address: " << host << "\n";
        return false;
    }

    if (connect(sock.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "[Client] TCP connect failed.\n";
        return false;
    }

    std::vector<net::Packet> requests = {
        {net::MessageType::PING, "health_check"},
        {net::MessageType::ECHO_REQ, "Qualcomm_Modem_Telemetry_Frame_01"},
        {net::MessageType::TELEMETRY, "SNR=28.5dB;RSSI=-64dBm"},
        {net::MessageType::STATS_REQ, ""}
    };

    std::vector<std::uint8_t> rxBuf;
    std::uint8_t chunk[1024];

    for (const auto& req : requests) {
        auto frame = net::encodePacket(req);
        if (send(sock.get(), reinterpret_cast<const char*>(frame.data()), static_cast<int>(frame.size()), 0) <= 0) {
            return false;
        }

        while (true) {
            int n = recv(sock.get(), reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
            if (n <= 0) return false;
            rxBuf.insert(rxBuf.end(), chunk, chunk + n);

            net::Packet resp;
            auto status = net::decodePacket(rxBuf, resp);
            if (status == net::DecodeStatus::OK) {
                std::cout << "[TCP Response] type=" << net::messageTypeToString(resp.type)
                          << " payload=\"" << resp.payload << "\"\n";
                break;
            } else if (status != net::DecodeStatus::INCOMPLETE) {
                std::cerr << "[Client] Protocol error decoding TCP response.\n";
                return false;
            }
        }
    }

    return true;
}

bool runUdpProbe(const std::string& host, std::uint16_t port) {
    net::ScopedSocket sock(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (!sock.valid()) return false;
    net::setRecvTimeout(sock.get(), 2000);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

    net::Packet pkt{net::MessageType::TELEMETRY, "SENSOR_TEMP=42.3C;BATTERY=98%"};
    auto frame = net::encodePacket(pkt);

    if (sendto(sock.get(), reinterpret_cast<const char*>(frame.data()), static_cast<int>(frame.size()), 0,
               reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) <= 0) {
        return false;
    }

    std::uint8_t buf[1024];
    sockaddr_in from{};
    SocketLen fromLen = sizeof(from);
    int n = recvfrom(sock.get(), reinterpret_cast<char*>(buf), sizeof(buf), 0,
                     reinterpret_cast<sockaddr*>(&from), &fromLen);
    if (n <= 0) {
        std::cerr << "[Client] UDP receive timeout.\n";
        return false;
    }

    std::vector<std::uint8_t> rx(buf, buf + n);
    net::Packet resp;
    if (net::decodePacket(rx, resp) == net::DecodeStatus::OK) {
        std::cout << "[UDP Response] type=" << net::messageTypeToString(resp.type)
                  << " payload=\"" << resp.payload << "\"\n";
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    std::uint16_t tcpPort = 8080;
    std::uint16_t udpPort = 8081;

    if (argc >= 2) host = argv[1];
    if (argc >= 3) tcpPort = static_cast<std::uint16_t>(std::stoi(argv[2]));
    if (argc >= 4) udpPort = static_cast<std::uint16_t>(std::stoi(argv[3]));

    net::SocketRuntime runtime;
    if (!runtime.isReady()) return 1;

    std::cout << "Running TCP client test against " << host << ":" << tcpPort << "...\n";
    if (!runTcpSession(host, tcpPort)) return 1;

    std::cout << "Running UDP telemetry probe against " << host << ":" << udpPort << "...\n";
    if (!runUdpProbe(host, udpPort)) return 1;

    std::cout << "All TCP & UDP client checks completed successfully.\n";
    return 0;
}
