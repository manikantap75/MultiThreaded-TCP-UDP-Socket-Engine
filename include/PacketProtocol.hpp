#pragma once

/**
 * @file PacketProtocol.hpp
 * @brief Binary packet framing & CRC32 integrity verification for TCP/UDP streams.
 *
 * Frame Layout (Network Byte Order / Big-Endian):
 *   +------------+----------+------------+------------------+------------+
 *   | Magic (4B) | Type(1B) | Length(4B) | Payload (N B)    | CRC32 (4B) |
 *   +------------+----------+------------+------------------+------------+
 *   Magic: 0x504E5231 ('PNR1')
 *   CRC32 is computed over [Type + Length + Payload].
 */

#include <cstdint>
#include <string>
#include <vector>

namespace net {

constexpr std::uint32_t kProtocolMagic = 0x504E5231U; // "PNR1"
constexpr std::size_t kHeaderSize = 9;                // 4 (Magic) + 1 (Type) + 4 (Length)
constexpr std::size_t kTrailerSize = 4;               // 4 (CRC32)
constexpr std::uint32_t kMaxPayloadBytes = 64 * 1024; // 64 KB safety cap

enum class MessageType : std::uint8_t {
    PING      = 0x01,
    PONG      = 0x02,
    ECHO_REQ  = 0x03,
    ECHO_RESP = 0x04,
    TELEMETRY = 0x05,
    STATS_REQ = 0x06,
    STATS_RSP = 0x07,
    ERR_FRAME = 0xFF
};

struct Packet {
    MessageType type{MessageType::PING};
    std::string payload;
};

enum class DecodeStatus {
    OK,
    INCOMPLETE,
    INVALID_MAGIC,
    PAYLOAD_TOO_LARGE,
    CRC_MISMATCH
};

/**
 * @brief Computes IEEE 802.3 CRC32 over a byte buffer.
 */
std::uint32_t computeCrc32(const std::uint8_t* data, std::size_t len);

/**
 * @brief Serializes a Packet into a framed byte buffer ready for send()/sendto().
 */
std::vector<std::uint8_t> encodePacket(const Packet& pkt);

/**
 * @brief Attempts to parse one complete framed Packet from a byte buffer.
 * @param buffer Raw incoming bytes; consumed bytes are erased upon DecodeStatus::OK.
 */
DecodeStatus decodePacket(std::vector<std::uint8_t>& buffer, Packet& outPacket);

std::string messageTypeToString(MessageType type);

} // namespace net
