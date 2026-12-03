# Multi-Threaded TCP/UDP Server & Socket Engine (`C++17`)

A concurrent, cross-platform **TCP & UDP Socket Engine** built in modern **C++17** using **POSIX Sockets (Linux) / Winsock2 (Windows)**, a **custom worker ThreadPool** (`std::mutex`, `std::condition_variable`), **RAII socket handles**, and a **binary length-prefixed framing protocol with IEEE 802.3 CRC32 checksum validation**.

Designed to showcase core **Systems, Networking, Concurrency, and Embedded/Platform Software** skills.

---

## Architecture

```
                     +----------------------------------+
                     |       Client Applications        |
                     |   (TCP Stream / UDP Datagrams)   |
                     +--------+----------------+--------+
                              |                |
               TCP Port 8080  |                |  UDP Port 8081
                              v                v
                     +---------------+  +---------------+
                     |   TcpServer   |  |   UdpServer   |
                     | (Accept Loop) |  | (Recvfrom)    |
                     +-------+-------+  +-------+-------+
                             |                  |
                             +--------+---------+
                                      | Enqueue Tasks
                                      v
                     +----------------------------------+
                     |        ThreadPool (Workers)      |
                     |  mutex + condition_variable      |
                     +----------------+-----------------+
                                      |
                                      v
                     +----------------------------------+
                     |   PacketProtocol (PNR1 Frame)    |
                     |  Length Framing + CRC32 Verify   |
                     +----------------------------------+
```

---

## Binary Protocol Frame Format (`PNR1`)

TCP is a byte stream (not message-oriented), so naive `recv()` calls can suffer from **packet fragmentation** or **sticky/coalesced packets**. This engine solves that with deterministic big-endian binary framing:

```
+---------------+------------+---------------+--------------------+---------------+
| Magic (4 B)   | Type (1 B) | Length (4 B)  | Payload (N Bytes)  | CRC32 (4 B)   |
| 0x504E5231    | PING/ECHO  | Big-Endian    | UTF-8 / Binary     | IEEE 802.3    |
+---------------+------------+---------------+--------------------+---------------+
```

- **Magic (`0x504E5231` / `"PNR1"`):** Rejects malformed/unauthorized streams immediately.
- **Length Prefix:** Safely accumulates partial `recv()` chunks until the full frame arrives.
- **CRC32 Checksum:** Computed over `[Type + Length + Payload]` to detect bit-level corruption across unreliable links (especially critical over UDP).

---

## Key Engineering Highlights

- **Cross-Platform RAII Socket Wrapper (`include/SocketCompat.hpp`):** Automatic descriptor cleanup (`closesocket` / `close`) via `ScopedSocket` preventing file-descriptor leaks even on exceptions or early returns.
- **Zero-Busy-Wait Thread Pool (`include/ThreadPool.hpp`):** Fixed worker threads synchronized with `std::unique_lock<std::mutex>` and `std::condition_variable`, returning `std::future<T>` for task results.
- **Lock-Free Metrics:** `std::atomic<uint64_t>` counters for active connections, packets processed, bytes RX/TX, and CRC32 error counts.
- **Clean Signal Shutdown:** Handles `SIGINT` (`Ctrl+C`) gracefully using `SO_RCVTIMEO` timeouts and worker thread joining.

---

## Project Structure

```text
MultiThreaded-TCP-UDP-Socket-Engine/
├── include/
│   ├── SocketCompat.hpp          # Cross-platform POSIX / Winsock2 RAII wrapper
│   ├── ThreadPool.hpp            # Worker pool (mutex + condition_variable + future)
│   ├── PacketProtocol.hpp        # Binary PNR1 framing & IEEE 802.3 CRC32 interface
│   ├── TcpServer.hpp             # Multi-threaded TCP accept & session handler
│   └── UdpServer.hpp             # Concurrent UDP datagram handler
├── src/
│   ├── ThreadPool.cpp            # Worker loop and graceful shutdown
│   ├── PacketProtocol.cpp        # Big-endian serialization, CRC32 & stream decoder
│   ├── TcpServer.cpp             # Non-blocking timeout accept loop & atomic metrics
│   ├── UdpServer.cpp             # UDP recvfrom dispatcher & response sender
│   ├── server_main.cpp           # Dual-protocol server binary (TCP 8080, UDP 8081)
│   └── client_main.cpp           # Automated TCP & UDP verification client
├── tests/
│   └── test_protocol_and_pool.cpp# Framing, fragmentation, CRC32 & loopback tests
├── docs/
│   └── codespaces-live-run.png   # Verified GitHub Codespaces execution screenshot
├── CMakeLists.txt                # Cross-platform CMake build configuration
└── Makefile                      # GCC/Clang build & test runner
```

---

## Supported Protocol Message Types

| Opcode | Name | Purpose |
| :--- | :--- | :--- |
| `0x01` | `PING` | Health-check request (returns `PONG`) |
| `0x02` | `PONG` | Health-check response |
| `0x03` | `ECHO_REQ` | Echo request carrying UTF-8/binary payload |
| `0x04` | `ECHO_RESP` | Echo / telemetry acknowledgement response |
| `0x05` | `TELEMETRY` | Device/sensor telemetry frame (used over TCP & UDP) |
| `0x06` | `STATS_REQ` | Queries live atomic server telemetry counters |
| `0x07` | `STATS_RSP` | Returns connections, packet count, RX/TX bytes, CRC errors |
| `0xFF` | `ERR_FRAME` | Protocol framing or CRC32 validation error |

---

## How the Engine Works (Implementation Flow)

1. **Startup (`src/server_main.cpp`):** Initializes `net::SocketRuntime` (Winsock2 on Windows, no-op on Linux), creates a `net::ThreadPool` sized to `std::thread::hardware_concurrency()`, and launches `TcpServer` (port `8080`) and `UdpServer` (port `8081`).
2. **Connection & Datagram Dispatch:**
   - `TcpServer::acceptLoop()` accepts incoming TCP connections and enqueues `handleClient()` tasks onto the `ThreadPool`.
   - `UdpServer::receiveLoop()` reads incoming datagrams via `recvfrom()` and enqueues `handleDatagram()` tasks onto the `ThreadPool`.
3. **Stream Framing & Integrity (`src/PacketProtocol.cpp`):** `decodePacket()` checks the `0x504E5231` magic header, waits for `9 + payloadLen + 4` bytes if fragmented (`DecodeStatus::INCOMPLETE`), and verifies IEEE 802.3 CRC32 before dispatching to `processPacket()`.
4. **Graceful Shutdown (`SIGINT`):** `SO_RCVTIMEO` wakes the accept/receive loops periodically so `stop()` closes sockets, joins listener threads, and `ThreadPool::shutdown()` drains pending tasks cleanly.

---

## Build & Run Instructions

### Option A: Linux / WSL / macOS (`g++` + `make`)
```bash
make
make test          # Runs framing, CRC32 corruption, threadpool & live TCP/UDP tests

# Run Server (Terminal 1)
./build/server 8080 8081

# Run Client Probe (Terminal 2)
./build/client 127.0.0.1 8080 8081
```

### Option B: CMake (Windows MSVC / MinGW or Linux)
```bash
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

---

## Verified Live Execution (GitHub Codespaces — Linux POSIX)

Compiled and verified end-to-end inside a **GitHub Codespaces Linux container** (`g++` with `-Wall -Wextra -Werror`) running the live TCP (`8080`) + UDP (`8081`) server and client probe:

```text
Shutting down servers...
[TCP] Server stopped cleanly.
[UDP] Server stopped cleanly.
Final TCP Stats: conn=1, packets=4, crc_err=0
Final UDP Stats: rx=1, tx=1, bad=0
```

![Codespaces Live TCP/UDP Server Execution](docs/codespaces-live-run.png)

---

## Interview Talking Points (Qualcomm / Systems Roles)

1. **Why length-prefix framing over TCP?**  
   TCP guarantees byte order, not message boundaries ("TCP sticky packet problem"). Reading a 9-byte header first tells the parser exactly how many payload + trailer bytes to wait for.
2. **Why use a ThreadPool instead of spawning one thread per connection?**  
   Spawning unbounded threads causes high context-switch overhead and memory exhaustion under load (C10K problem). A fixed `ThreadPool` bounds resource usage cleanly.
3. **Why CRC32 on application frames?**  
   While TCP/UDP have 16-bit checksums, application-level CRC32 protects against serialization bugs, buffer overwrites, or corrupt intermediate proxies.
4. **How are race conditions prevented?**  
   The task queue is guarded by `std::mutex` + `std::condition_variable`, and shared server statistics use `std::atomic` counters without lock contention.
