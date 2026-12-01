#include "PacketProtocol.hpp"

#include <cstring>

namespace net {

namespace {

void writeUint32BE(std::vector<std::uint8_t>& out, std::uint32_t val) {
    out.push_back(static_cast<std::uint8_t>((val >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((val >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((val >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(val & 0xFF));
}

std::uint32_t readUint32BE(const std::uint8_t* ptr) {
    return (static_cast<std::uint32_t>(ptr[0]) << 24) |
           (static_cast<std::uint32_t>(ptr[1]) << 16) |
           (static_cast<std::uint32_t>(ptr[2]) << 8) |
           static_cast<std::uint32_t>(ptr[3]);
}

} // namespace

std::uint32_t computeCrc32(const std::uint8_t* data, std::size_t len) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= static_cast<std::uint32_t>(data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 1U) {
                crc = (crc >> 1) ^ 0xEDB88320U;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

std::vector<std::uint8_t> encodePacket(const Packet& pkt) {
    const std::uint32_t payloadLen = static_cast<std::uint32_t>(pkt.payload.size());
    std::vector<std::uint8_t> frame;
    frame.reserve(kHeaderSize + payloadLen + kTrailerSize);

    // 1. Magic (4 bytes)
    writeUint32BE(frame, kProtocolMagic);

    // 2. Message Type (1 byte)
    frame.push_back(static_cast<std::uint8_t>(pkt.type));

    // 3. Payload Length (4 bytes)
    writeUint32BE(frame, payloadLen);

    // 4. Payload
    frame.insert(frame.end(), pkt.payload.begin(), pkt.payload.end());

    // 5. CRC32 computed over [Type + Length + Payload] (starting at byte offset 4)
    const std::uint32_t crc = computeCrc32(frame.data() + 4, 1 + 4 + payloadLen);
    writeUint32BE(frame, crc);

    return frame;
}

DecodeStatus decodePacket(std::vector<std::uint8_t>& buffer, Packet& outPacket) {
    if (buffer.size() < kHeaderSize) {
        return DecodeStatus::INCOMPLETE;
    }

    const std::uint32_t magic = readUint32BE(buffer.data());
    if (magic != kProtocolMagic) {
        return DecodeStatus::INVALID_MAGIC;
    }

    const std::uint8_t rawType = buffer[4];
    const std::uint32_t payloadLen = readUint32BE(buffer.data() + 5);

    if (payloadLen > kMaxPayloadBytes) {
        return DecodeStatus::PAYLOAD_TOO_LARGE;
    }

    const std::size_t totalFrameLen = kHeaderSize + payloadLen + kTrailerSize;
    if (buffer.size() < totalFrameLen) {
        return DecodeStatus::INCOMPLETE;
    }

    const std::uint32_t expectedCrc = readUint32BE(buffer.data() + kHeaderSize + payloadLen);
    const std::uint32_t actualCrc = computeCrc32(buffer.data() + 4, 1 + 4 + payloadLen);

    if (expectedCrc != actualCrc) {
        return DecodeStatus::CRC_MISMATCH;
    }

    outPacket.type = static_cast<MessageType>(rawType);
    outPacket.payload.assign(
        reinterpret_cast<const char*>(buffer.data() + kHeaderSize),
        payloadLen
    );

    buffer.erase(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(totalFrameLen));
    return DecodeStatus::OK;
}

std::string messageTypeToString(MessageType type) {
    switch (type) {
        case MessageType::PING:      return "PING";
        case MessageType::PONG:      return "PONG";
        case MessageType::ECHO_REQ:  return "ECHO_REQ";
        case MessageType::ECHO_RESP: return "ECHO_RESP";
        case MessageType::TELEMETRY: return "TELEMETRY";
        case MessageType::STATS_REQ: return "STATS_REQ";
        case MessageType::STATS_RSP: return "STATS_RSP";
        case MessageType::ERR_FRAME: return "ERR_FRAME";
        default:                     return "UNKNOWN";
    }
}

} // namespace net
