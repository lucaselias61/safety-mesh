// Checks closest_points on distances known by hand.

#include "distances.hpp"

#include <cmath>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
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

bool near(const std::optional<ClosestPoints> &a, double b) {
  return a && std::abs(a->meters - b) < 1e-9;
}

bool near(const Point3 &a, const Point3 &b) {
  return std::abs(a[0] - b[0]) < 1e-9 && std::abs(a[1] - b[1]) < 1e-9 &&
         std::abs(a[2] - b[2]) < 1e-9;
}

/// One camera that sees one person with these keypoints.
WorldDetections seen(const std::string &serial, std::int64_t timestamp_ns,
                     const std::vector<Point3> &points) {
  WorldPerson person;
  for (const auto &point : points)
    person.keypoints.push_back({0, point});
  return {serial, 0, timestamp_ns, true, {person}};
}

// 1 m up, then 1 m along x, then a 0.5 m tool along x.
const WorldRobot arm{"arm",
                     0,
                     std::vector<Point3>{{0, 0, 0}, {0, 0, 1}, {1, 0, 1}},
                     {1.5, 0, 1},
                     false};

void test_links() {
  // Next to the middle of a link, far from both joints.
  const auto middle = closest_points(arm, {seen("a", 1, {{0.5, 2, 1}})}, 0);
  CHECK(near(middle, 2));
  CHECK(middle && near(middle->person, {0.5, 2, 1}));
  CHECK(middle && near(middle->robot, {0.5, 0, 1}));
  // Next to the tool.
  CHECK(near(closest_points(arm, {seen("a", 1, {{1.25, 0, 2}})}, 0), 1));
  // Past the TCP.
  CHECK(near(closest_points(arm, {seen("a", 1, {{4.5, 4, 1}})}, 0), 5));
}

void test_no_joints() {
  const WorldRobot robot{"tcp", 0, std::nullopt, {1, 0, 0}, false};
  try {
    closest_points(robot, {seen("a", 1, {{0, 0, 0}})}, 0);
    CHECK(false);
  } catch (const std::invalid_argument &) {
  }
}

void test_cameras() {
  // The closest keypoint of any camera counts.
  const std::vector<WorldDetections> cameras{
      seen("a", 10, {{0, 5, 0}, {0, 3, 0}}),
      seen("b", 5, {{0, 1, 0}}),
  };
  CHECK(near(closest_points(arm, cameras, 0), 1));
  CHECK(near(closest_points(arm, cameras, 6), 3)); // b is too old.
  CHECK(!closest_points(arm, cameras, 11));
  CHECK(!closest_points(arm, {}, 0));
  CHECK(!closest_points(arm, {seen("a", 1, {})}, 0));
}

} // namespace

int main() {
  test_links();
  test_no_joints();
  test_cameras();
  std::printf(failures ? "distances tests FAILED\n"
                       : "distances tests passed\n");
  return failures ? 1 : 0;
}
