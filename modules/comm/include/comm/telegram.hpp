#pragma once

#include <comm/codec.hpp>
#include <comm/udp.hpp>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

// DetectionTelegram over UDP, one per datagram.
// - TelegramSender for cam_node, TelegramReceiver for the manager.
// - Sequence and timestamp checks stay with the receiver's caller.
namespace comm {

enum class SendResult : std::uint8_t { sent, too_large, failed };

const char *to_string(SendResult result);

// Sends telegrams to one host. Not thread-safe.
class TelegramSender {
public:
  // Throws like UdpSender if host cannot be resolved.
  TelegramSender(const std::string &host, std::uint16_t port);

  // Sets protocol_version and sequence, then encodes and sends.
  // - sequence goes up on every call, sent or not, so the receiver sees the
  //   gap.
  SendResult send(DetectionTelegram telegram);

private:
  UdpSender sender_;
  std::uint64_t sequence_ = 0;
  std::string datagram_; // Reused between sends.
};

struct PollResult {
  ReceiveStatus status;
  // Set only when status is Ok.
  DecodeError error = DecodeError::None;

  // A telegram arrived and decoded.
  bool ok() const {
    return status == ReceiveStatus::Ok && error == DecodeError::None;
  }
};

// Receives telegrams on a local port. Not thread-safe.
class TelegramReceiver {
public:
  // Throws like UdpReceiver.
  explicit TelegramReceiver(std::uint16_t port,
                            const std::string &address = "0.0.0.0");

  // The bound local port.
  std::uint16_t port() const { return receiver_.port(); }

  // Waits up to timeout for one datagram and decodes it into telegram.
  // - telegram is valid only if the result is ok().
  // - Timeout also on signals, so a loop can check for shutdown.
  PollResult poll(DetectionTelegram &telegram,
                  std::chrono::milliseconds timeout);

private:
  UdpReceiver receiver_;
  std::vector<char> buffer_; // kMaxDatagramSize bytes.
};

} // namespace comm
