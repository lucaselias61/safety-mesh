#include <comm/telegram.hpp>

namespace comm {

const char *to_string(SendResult result) {
  switch (result) {
  case SendResult::sent:
    return "sent";
  case SendResult::too_large:
    return "telegram too large for one datagram";
  case SendResult::failed:
    return "send failed";
  }
  return "unknown";
}

TelegramSender::TelegramSender(const std::string &host, std::uint16_t port)
    : sender_(host, port) {}

SendResult TelegramSender::send(DetectionTelegram telegram) {
  telegram.set_protocol_version(kProtocolVersion);
  telegram.set_sequence(sequence_++);
  if (!encode(telegram, datagram_))
    return SendResult::too_large;
  return sender_.send(datagram_) ? SendResult::sent : SendResult::failed;
}

TelegramReceiver::TelegramReceiver(std::uint16_t port,
                                   const std::string &address)
    : receiver_(port, address), buffer_(kMaxDatagramSize) {}

PollResult TelegramReceiver::poll(DetectionTelegram &telegram,
                                  std::chrono::milliseconds timeout) {
  const auto received =
      receiver_.receive(buffer_.data(), buffer_.size(), timeout);
  if (received.status != ReceiveStatus::Ok)
    return {received.status};
  return {received.status, decode(buffer_.data(), received.size, telegram)};
}

} // namespace comm
