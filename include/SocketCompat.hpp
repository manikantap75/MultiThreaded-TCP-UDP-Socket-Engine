#pragma once

/**
 * @file SocketCompat.hpp
 * @brief Cross-platform socket abstraction layer (POSIX on Linux/macOS, Winsock2 on Windows).
 *        Provides RAII-managed socket descriptors and unified error reporting.
 */

#include <cstdint>
#include <string>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using SocketHandle = SOCKET;
    constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
    using SocketLen = int;
#else
    #include <arpa/inet.h>
    #include <cerrno>
    #include <cstring>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <sys/time.h>
    #include <unistd.h>
    using SocketHandle = int;
    constexpr SocketHandle kInvalidSocket = -1;
    using SocketLen = socklen_t;
#endif

namespace net {

/**
 * @brief RAII initializer for Windows Winsock2 (no-op on POSIX/Linux).
 */
class SocketRuntime {
public:
    SocketRuntime() {
#ifdef _WIN32
        WSADATA wsaData{};
        initialized_ = (WSAStartup(MAKEWORD(2, 2), &wsaData) == 0);
#else
        initialized_ = true;
#endif
    }

    ~SocketRuntime() {
#ifdef _WIN32
        if (initialized_) {
            WSACleanup();
        }
#endif
    }

    SocketRuntime(const SocketRuntime&) = delete;
    SocketRuntime& operator=(const SocketRuntime&) = delete;

    bool isReady() const { return initialized_; }

private:
    bool initialized_ = false;
};

inline void closeSocket(SocketHandle sock) {
    if (sock == kInvalidSocket) return;
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
}

inline int lastSocketError() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

inline bool setRecvTimeout(SocketHandle sock, int timeoutMs) {
#ifdef _WIN32
    DWORD tv = static_cast<DWORD>(timeoutMs);
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#else
    struct timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0;
#endif
}

inline bool setReuseAddr(SocketHandle sock) {
    int opt = 1;
    return setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt)) == 0;
}

/**
 * @brief RAII wrapper around a raw SocketHandle ensuring automatic cleanup on scope exit.
 */
class ScopedSocket {
public:
    explicit ScopedSocket(SocketHandle sock = kInvalidSocket) : sock_(sock) {}
    ~ScopedSocket() { reset(); }

    ScopedSocket(const ScopedSocket&) = delete;
    ScopedSocket& operator=(const ScopedSocket&) = delete;

    ScopedSocket(ScopedSocket&& other) noexcept : sock_(other.sock_) {
        other.sock_ = kInvalidSocket;
    }

    ScopedSocket& operator=(ScopedSocket&& other) noexcept {
        if (this != &other) {
            reset();
            sock_ = other.sock_;
            other.sock_ = kInvalidSocket;
        }
        return *this;
    }

    SocketHandle get() const { return sock_; }
    bool valid() const { return sock_ != kInvalidSocket; }

    SocketHandle release() {
        SocketHandle tmp = sock_;
        sock_ = kInvalidSocket;
        return tmp;
    }

    void reset(SocketHandle newSock = kInvalidSocket) {
        if (sock_ != kInvalidSocket) {
            closeSocket(sock_);
        }
        sock_ = newSock;
    }

private:
    SocketHandle sock_;
};

} // namespace net
