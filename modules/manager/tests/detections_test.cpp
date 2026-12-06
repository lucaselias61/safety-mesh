// Checks to_world and DetectionPoller over loopback. No camera.

#include "detections.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

using namespace std::chrono_literals;

bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

// Camera 1 m along world x, rotated 90 degrees about z.
const Transform camera_to_world{
    {{0, -1, 0, 1}, {1, 0, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

comm::DetectionTelegram telegram(const std::string &serial,
                                 std::int64_t timestamp_ns) {
  comm::DetectionTelegram t;
  t.set_serial(serial);
  t.set_timestamp_ns(timestamp_ns);
  t.set_calibration_valid(true);
  auto *keypoint = t.add_persons()->add_keypoints();
  keypoint->set_index(0);
  keypoint->mutable_point()->set_x(1);
  keypoint->mutable_point()->set_y(2);
  keypoint->mutable_point()->set_z(3);
  return t;
}

void test_to_world() {
  const auto world = detection_to_world(telegram("cam", 5), camera_to_world);
  CHECK(world.serial == "cam");
  CHECK(world.timestamp_ns == 5);
  CHECK(world.persons.size() == 1);
  const auto &p = world.persons[0].keypoints[0].point;
  // x' = -y + 1, y' = x, z' = z.
  CHECK(near(p[0], -1) && near(p[1], 1) && near(p[2], 3));
}

void test_latest() {
  LatestDetections latest;
  latest.update({"a", 0, 10, true, {}});
  latest.update({"b", 0, 20, true, {}});
  latest.update({"a", 1, 30, true, {}}); // Replaces only a.
  const auto all = latest.copy();
  CHECK(all.size() == 2);
  CHECK(all[0].serial == "a" && all[0].timestamp_ns == 30);
  CHECK(all[1].serial == "b" && all[1].timestamp_ns == 20);
}

void test_poller() {
  std::vector<std::string> warnings;
  DetectionPoller poller(0, {{"cam", camera_to_world, 0.1, {}}},
                         [&](std::string_view m) { warnings.emplace_back(m); });
  comm::TelegramSender cam("127.0.0.1", poller.port());
  comm::TelegramSender other("127.0.0.1", poller.port());

  cam.send(telegram("cam", 10));
  const auto first = poller.poll(500ms);
  CHECK(first && first->serial == "cam");

  other.send(telegram("other", 20)); // Not configured: dropped, warns once.
  CHECK(!poller.poll(500ms));
  other.send(telegram("other", 30));
  CHECK(!poller.poll(500ms));
  CHECK(warnings.size() == 1);

  cam.send(telegram("cam", 40));
  CHECK(poller.poll(500ms).has_value());
  CHECK(poller.lost("cam") == 0);

  CHECK(!poller.poll(10ms)); // Timeout.
}

void test_sequence() {
  std::vector<std::string> warnings;
  DetectionPoller poller(0, {{"cam", camera_to_world, 0.1, {}}},
                         [&](std::string_view m) { warnings.emplace_back(m); });
  comm::TelegramSender cam("127.0.0.1", poller.port());

  cam.send(telegram("cam", 10)); // Sequence 0.
  CHECK(poller.poll(500ms).has_value());
  cam.send(telegram("cam", 10)); // Sequence 1, not newer: dropped.
  CHECK(!poller.poll(500ms));
  cam.send(telegram("cam", 20)); // Sequence 2: 1 lost since 0.
  CHECK(poller.poll(500ms).has_value());
  CHECK(poller.lost("cam") == 1);
  CHECK(warnings.size() == 1);

  // A new sender starts again at 0 with newer captures: restart, kept.
  comm::TelegramSender restarted("127.0.0.1", poller.port());
  restarted.send(telegram("cam", 30));
  CHECK(poller.poll(500ms).has_value());
  CHECK(poller.lost("cam") == 1);
  CHECK(warnings.size() == 2);
}

} // namespace

int main() {
  test_to_world();
  test_latest();
  test_poller();
  test_sequence();
  std::printf(failures ? "detections tests FAILED\n"
                       : "detections tests passed\n");
  return failures ? 1 : 0;
}
