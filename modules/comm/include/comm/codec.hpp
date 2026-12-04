#pragma once

#include <comm/detection_telegram.pb.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace comm {

// Bump when the datagram layout changes incompatibly.
inline constexpr std::uint32_t kProtocolVersion = 1;

// Max datagram size, CRC included.
//
// - Above the 1500-byte MTU, so the kernel fragments and reassembles it.
// - Fine on one host. Across a real network one lost fragment drops it all.
// - Size receive buffers with this, or larger datagrams come back as Truncated.
inline constexpr std::size_t kMaxDatagramSize = 8192;

// Datagram layout: [protobuf payload][CRC-32 of payload, 4 bytes big-endian].
inline constexpr std::size_t kChecksumSize = 4;

enum class DecodeError : std::uint8_t {
  None,
  TooShort,
  BadChecksum,
  Malformed,
  UnsupportedVersion,
};

const char *to_string(DecodeError error);

// Serializes `telegram` into `out` (reused to avoid per-packet allocations).
// Returns false if the datagram would exceed kMaxDatagramSize.
bool encode(const DetectionTelegram &telegram, std::string &out);

// Validates and parses one received datagram into `out`.
DecodeError decode(const void *data, std::size_t size, DetectionTelegram &out);

// CRC-32 (IEEE 802.3), exposed for tests and for non-protobuf telegrams.
std::uint32_t crc32(const void *data, std::size_t size);

} // namespace comm
