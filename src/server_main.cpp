#include "SocketCompat.hpp"
#include "TcpServer.hpp"
#include "ThreadPool.hpp"
#include "UdpServer.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

namespace {
std::atomic<bool> g_keepRunning{true};

void handleSignal(int) {
    g_keepRunning.store(false);
}
} // namespace

int main(int argc, char* argv[]) {
    std::uint16_t tcpPort = 8080;
    std::uint16_t udpPort = 8081;
    std::size_t workers = std::thread::hardware_concurrency();
    if (workers == 0) workers = 4;

    if (argc >= 2) tcpPort = static_cast<std::uint16_t>(std::stoi(argv[1]));
    if (argc >= 3) udpPort = static_cast<std::uint16_t>(std::stoi(argv[2]));

    net::SocketRuntime runtime;
    if (!runtime.isReady()) {
        std::cerr << "Failed to initialize socket runtime.\n";
        return 1;
    }

    std::signal(SIGINT, handleSignal);

    net::ThreadPool pool(workers);
    net::TcpServer tcpServer(tcpPort, pool);
    net::UdpServer udpServer(udpPort, pool);

    if (!tcpServer.start() || !udpServer.start()) {
        std::cerr << "Server startup failed.\n";
        return 1;
    }

    std::cout << "Socket Engine running. Press Ctrl+C to shut down.\n";
    while (g_keepRunning.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    std::cout << "\nShutting down servers...\n";
    tcpServer.stop();
    udpServer.stop();
    pool.shutdown();

    auto tStats = tcpServer.getStats();
    auto uStats = udpServer.getStats();
    std::cout << "Final TCP Stats: conn=" << tStats.totalConnections
              << ", packets=" << tStats.packetsProcessed
              << ", crc_err=" << tStats.crcErrors << "\n";
    std::cout << "Final UDP Stats: rx=" << uStats.datagramsReceived
              << ", tx=" << uStats.datagramsSent
              << ", bad=" << uStats.malformedDatagrams << "\n";

    return 0;
}
