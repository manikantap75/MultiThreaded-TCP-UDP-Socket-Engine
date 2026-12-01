#include "PacketProtocol.hpp"
#include "SocketCompat.hpp"
#include "TcpServer.hpp"
#include "ThreadPool.hpp"
#include "UdpServer.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <future>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

void testPacketFramingAndCrc() {
    net::Packet original{net::MessageType::ECHO_REQ, "Qualcomm_5G_NR_Test_Payload"};
    auto bytes = net::encodePacket(original);

    // 1. Valid decode
    std::vector<std::uint8_t> stream = bytes;
    net::Packet decoded;
    assert(net::decodePacket(stream, decoded) == net::DecodeStatus::OK);
    assert(decoded.type == original.type);
    assert(decoded.payload == original.payload);
    assert(stream.empty());

    // 2. Partial / fragmented TCP delivery simulation
    std::vector<std::uint8_t> partial(bytes.begin(), bytes.begin() + 6);
    assert(net::decodePacket(partial, decoded) == net::DecodeStatus::INCOMPLETE);
    partial.insert(partial.end(), bytes.begin() + 6, bytes.end());
    assert(net::decodePacket(partial, decoded) == net::DecodeStatus::OK);
    assert(decoded.payload == original.payload);

    // 3. Bit-flip corruption caught by CRC32
    std::vector<std::uint8_t> corrupted = bytes;
    corrupted[12] ^= 0xFF; // Flip a payload byte
    assert(net::decodePacket(corrupted, decoded) == net::DecodeStatus::CRC_MISMATCH);

    // 4. Invalid magic bytes
    std::vector<std::uint8_t> badMagic = bytes;
    badMagic[0] = 0x00;
    assert(net::decodePacket(badMagic, decoded) == net::DecodeStatus::INVALID_MAGIC);

    std::cout << "[PASS] testPacketFramingAndCrc\n";
}

void testThreadPoolConcurrency() {
    net::ThreadPool pool(4);
    std::atomic<int> counter{0};
    std::vector<std::future<int>> futures;

    for (int i = 0; i < 200; ++i) {
        futures.push_back(pool.enqueue([&counter, i]() {
            counter.fetch_add(1);
            return i * 2;
        }));
    }

    for (int i = 0; i < 200; ++i) {
        assert(futures[static_cast<std::size_t>(i)].get() == i * 2);
    }
    assert(counter.load() == 200);
    std::cout << "[PASS] testThreadPoolConcurrency\n";
}

void testLiveTcpAndUdpLoopback() {
    net::SocketRuntime runtime;
    assert(runtime.isReady());

    net::ThreadPool pool(4);
    net::TcpServer tcpServer(18080, pool);
    net::UdpServer udpServer(18081, pool);

    assert(tcpServer.start());
    assert(udpServer.start());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // TCP test with 4 concurrent client threads
    std::atomic<int> tcpSuccess{0};
    std::vector<std::thread> clients;
    for (int t = 0; t < 4; ++t) {
        clients.emplace_back([&tcpSuccess, t]() {
            net::ScopedSocket sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
            assert(sock.valid());

            sockaddr_in addr{};
            addr.sin_family = AF_INET;
            addr.sin_port = htons(18080);
            inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

            if (connect(sock.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
                return;
            }

            std::string msg = "client_" + std::to_string(t);
            auto frame = net::encodePacket({net::MessageType::ECHO_REQ, msg});
            send(sock.get(), reinterpret_cast<const char*>(frame.data()), static_cast<int>(frame.size()), 0);

            std::uint8_t buf[512];
            int n = recv(sock.get(), reinterpret_cast<char*>(buf), sizeof(buf), 0);
            if (n > 0) {
                std::vector<std::uint8_t> rx(buf, buf + n);
                net::Packet resp;
                if (net::decodePacket(rx, resp) == net::DecodeStatus::OK && resp.payload == msg) {
                    tcpSuccess.fetch_add(1);
                }
            }
        });
    }
    for (auto& c : clients) c.join();
    assert(tcpSuccess.load() == 4);

    // UDP loopback test
    net::ScopedSocket udpSock(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    assert(udpSock.valid());
    net::setRecvTimeout(udpSock.get(), 2000);

    sockaddr_in uAddr{};
    uAddr.sin_family = AF_INET;
    uAddr.sin_port = htons(18081);
    inet_pton(AF_INET, "127.0.0.1", &uAddr.sin_addr);

    auto uFrame = net::encodePacket({net::MessageType::PING, ""});
    sendto(udpSock.get(), reinterpret_cast<const char*>(uFrame.data()), static_cast<int>(uFrame.size()), 0,
           reinterpret_cast<sockaddr*>(&uAddr), sizeof(uAddr));

    std::uint8_t uBuf[512];
    sockaddr_in from{};
    SocketLen fromLen = sizeof(from);
    int un = recvfrom(udpSock.get(), reinterpret_cast<char*>(uBuf), sizeof(uBuf), 0,
                      reinterpret_cast<sockaddr*>(&from), &fromLen);
    assert(un > 0);
    std::vector<std::uint8_t> uRx(uBuf, uBuf + un);
    net::Packet uResp;
    assert(net::decodePacket(uRx, uResp) == net::DecodeStatus::OK);
    assert(uResp.type == net::MessageType::PONG);

    tcpServer.stop();
    udpServer.stop();
    pool.shutdown();
    std::cout << "[PASS] testLiveTcpAndUdpLoopback\n";
}

} // namespace

int main() {
    testPacketFramingAndCrc();
    testThreadPoolConcurrency();
    testLiveTcpAndUdpLoopback();
    std::cout << "ALL TESTS PASSED!\n";
    return 0;
}
