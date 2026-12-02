// Checks the datagram codec: round trip, byte layout, CRC-32, size limit and
// every decode error. Needs no network.

#include "check.hpp"

#include <comm/codec.hpp>

#include <google/protobuf/util/message_differencer.h>

#include <cstdint>
#include <cstring>
#include <string>

namespace {

using comm::DecodeError;

comm::DetectionTelegram sample_telegram() {
  comm::DetectionTelegram telegram;
  telegram.set_protocol_version(comm::kProtocolVersion);
  telegram.set_serial("233522074709");
  telegram.set_sequence(42);
  telegram.set_timestamp_ns(1762000000000000000LL);
  telegram.set_calibration_valid(true);

  auto *keypoint = telegram.add_persons()->add_keypoints();
  keypoint->set_index(9);
  keypoint->mutable_point()->set_x(1.5F);
  keypoint->mutable_point()->set_y(0.0F);
  keypoint->mutable_point()->set_z(2.0F);
  return telegram;
}

// Appends a valid big-endian CRC-32, as encode does, to arbitrary bytes.
std::string with_checksum(std::string payload) {
  const std::uint32_t crc = comm::crc32(payload.data(), payload.size());
  for (const int shift : {24, 16, 8, 0})
    payload.push_back(static_cast<char>(crc >> shift));
  return payload;
}

DecodeError decode(const std::string &datagram) {
  comm::DetectionTelegram telegram;
  return comm::decode(datagram.data(), datagram.size(), telegram);
}

void round_trip_preserves_every_field() {
  const auto sent = sample_telegram();
  std::string datagram;
  CHECK(comm::encode(sent, datagram));

  comm::DetectionTelegram received;
  CHECK(comm::decode(datagram.data(), datagram.size(), received) ==
        DecodeError::None);
  CHECK(google::protobuf::util::MessageDifferencer::Equals(sent, received));
}

void datagram_is_payload_then_big_endian_crc() {
  const auto telegram = sample_telegram();
  std::string datagram;
  CHECK(comm::encode(telegram, datagram));

  const std::string payload = telegram.SerializeAsString();
  CHECK(datagram.size() == payload.size() + comm::kChecksumSize);
  CHECK(datagram.compare(0, payload.size(), payload) == 0);
  CHECK(datagram == with_checksum(payload));
}

void crc32_matches_standard_check_value() {
  // CRC-32/IEEE 802.3 check value for "123456789".
  CHECK(comm::crc32("123456789", 9) == 0xCBF43926U);
  CHECK(comm::crc32("", 0) == 0U);
}

void encode_replaces_previous_buffer_contents() {
  std::string fresh;
  CHECK(comm::encode(sample_telegram(), fresh));
  std::string reused = "stale bytes from an earlier datagram";
  CHECK(comm::encode(sample_telegram(), reused));
  CHECK(reused == fresh);
}

void encode_rejects_frames_over_the_size_limit() {
  auto telegram = sample_telegram();
  while (telegram.ByteSizeLong() <= comm::kMaxDatagramSize)
    telegram.add_persons()->add_keypoints()->mutable_point()->set_x(1.0F);
  std::string datagram;
  CHECK(!comm::encode(telegram, datagram));
}

void decode_rejects_datagrams_shorter_than_the_crc() {
  for (std::size_t size = 0; size < comm::kChecksumSize; ++size)
    CHECK(decode(std::string(size, '\0')) == DecodeError::TooShort);
}

void decode_rejects_any_single_bit_error() {
  std::string datagram;
  CHECK(comm::encode(sample_telegram(), datagram));
  // Covers payload and CRC bytes; CRC-32 detects every single-bit error.
  for (std::size_t i = 0; i < datagram.size(); ++i) {
    for (int bit = 0; bit < 8; ++bit) {
      std::string corrupted = datagram;
      corrupted[i] = static_cast<char>(corrupted[i] ^ (1 << bit));
      CHECK(decode(corrupted) == DecodeError::BadChecksum);
    }
  }
}

void decode_rejects_unparseable_payload_with_valid_crc() {
  // 0xFF starts a varint that never ends.
  CHECK(decode(with_checksum("\xFF")) == DecodeError::Malformed);
}

void decode_rejects_other_protocol_versions() {
  auto telegram = sample_telegram();
  telegram.set_protocol_version(comm::kProtocolVersion + 1);
  std::string datagram;
  CHECK(comm::encode(telegram, datagram));
  CHECK(decode(datagram) == DecodeError::UnsupportedVersion);

  // An empty payload parses as an all-default telegram with version 0.
  CHECK(decode(with_checksum("")) == DecodeError::UnsupportedVersion);
}

void every_error_has_a_distinct_description() {
  const DecodeError errors[] = {
      DecodeError::None, DecodeError::TooShort, DecodeError::BadChecksum,
      DecodeError::Malformed, DecodeError::UnsupportedVersion};
  for (const auto a : errors) {
    CHECK(std::strcmp(comm::to_string(a), "unknown") != 0);
    for (const auto b : errors)
      if (a != b)
        CHECK(std::strcmp(comm::to_string(a), comm::to_string(b)) != 0);
  }
}

} // namespace

int main() {
  round_trip_preserves_every_field();
  datagram_is_payload_then_big_endian_crc();
  crc32_matches_standard_check_value();
  encode_replaces_previous_buffer_contents();
  encode_rejects_frames_over_the_size_limit();
  decode_rejects_datagrams_shorter_than_the_crc();
  decode_rejects_any_single_bit_error();
  decode_rejects_unparseable_payload_with_valid_crc();
  decode_rejects_other_protocol_versions();
  every_error_has_a_distinct_description();
  return test::finish("datagram_test");
}
