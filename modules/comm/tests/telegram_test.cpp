// TelegramSender to TelegramReceiver over 127.0.0.1: sequence and version
// stamping, size limit, timeout and decode errors.

#include "check.hpp"

#include <comm/telegram.hpp>

#include <chrono>
#include <cstring>
#include <string>

namespace {

using comm::DecodeError;
using comm::ReceiveStatus;
using comm::SendResult;
using std::chrono::milliseconds;

constexpr milliseconds kWait{1000};

comm::DetectionTelegram sample_telegram() {
  comm::DetectionTelegram telegram;
  telegram.set_serial("233522074709");
  telegram.set_timestamp_ns(1762000000000000000LL);
  telegram.set_calibration_valid(true);
  telegram.add_persons()->add_keypoints()->set_index(9);
  return telegram;
}

comm::DetectionTelegram too_large_telegram() {
  auto telegram = sample_telegram();
  while (telegram.ByteSizeLong() <= comm::kMaxDatagramSize)
    telegram.add_persons()->add_keypoints()->mutable_point()->set_x(1.0F);
  return telegram;
}

void round_trip_stamps_version_and_sequence() {
  comm::TelegramReceiver receiver(0, "127.0.0.1");
  comm::TelegramSender sender("127.0.0.1", receiver.port());

  // The sender overwrites both.
  auto sent = sample_telegram();
  sent.set_protocol_version(0);
  sent.set_sequence(99);
  CHECK(sender.send(sent) == SendResult::sent);

  comm::DetectionTelegram received;
  const auto result = receiver.poll(received, kWait);
  CHECK(result.ok());
  CHECK(received.protocol_version() == comm::kProtocolVersion);
  CHECK(received.sequence() == 0);
  CHECK(received.serial() == "233522074709");
  CHECK(received.timestamp_ns() == 1762000000000000000LL);
  CHECK(received.calibration_valid());
  CHECK(received.persons_size() == 1);
}

// A telegram that is not sent still uses up a sequence number.
void sequence_counts_unsent_telegrams() {
  comm::TelegramReceiver receiver(0, "127.0.0.1");
  comm::TelegramSender sender("127.0.0.1", receiver.port());

  CHECK(sender.send(sample_telegram()) == SendResult::sent);
  CHECK(sender.send(too_large_telegram()) == SendResult::too_large);
  CHECK(sender.send(sample_telegram()) == SendResult::sent);

  comm::DetectionTelegram received;
  CHECK(receiver.poll(received, kWait).ok());
  CHECK(received.sequence() == 0);
  CHECK(receiver.poll(received, kWait).ok());
  CHECK(received.sequence() == 2);
}

void poll_times_out_when_nothing_arrives() {
  comm::TelegramReceiver receiver(0, "127.0.0.1");
  comm::DetectionTelegram received;
  const auto result = receiver.poll(received, milliseconds{50});
  CHECK(result.status == ReceiveStatus::Timeout);
  CHECK(!result.ok());
}

void poll_reports_decode_errors() {
  comm::TelegramReceiver receiver(0, "127.0.0.1");
  comm::UdpSender raw("127.0.0.1", receiver.port());
  CHECK(raw.send(std::string(16, 'x')));

  comm::DetectionTelegram received;
  const auto result = receiver.poll(received, kWait);
  CHECK(result.status == ReceiveStatus::Ok);
  CHECK(result.error == DecodeError::BadChecksum);
  CHECK(!result.ok());
}

void every_send_result_has_a_distinct_description() {
  const SendResult results[] = {SendResult::sent, SendResult::too_large,
                                SendResult::failed};
  for (const auto a : results) {
    CHECK(std::strcmp(comm::to_string(a), "unknown") != 0);
    for (const auto b : results)
      if (a != b)
        CHECK(std::strcmp(comm::to_string(a), comm::to_string(b)) != 0);
  }
}

} // namespace

int main() {
  round_trip_stamps_version_and_sequence();
  sequence_counts_unsent_telegrams();
  poll_times_out_when_nothing_arrives();
  poll_reports_decode_errors();
  every_send_result_has_a_distinct_description();
  return test::finish("telegram_test");
}
