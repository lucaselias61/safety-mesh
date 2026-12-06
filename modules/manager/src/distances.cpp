#include "distances.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace {

Point3 subtract(const Point3 &a, const Point3 &b) {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

double dot(const Point3 &a, const Point3 &b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

double distance(const Point3 &a, const Point3 &b) {
  const Point3 gap = subtract(a, b);
  return std::sqrt(dot(gap, gap));
}

/// Base, joints and TCP in order.
std::vector<Point3> robot_points(const WorldRobot &robot) {
  if (!robot.joints)
    throw std::invalid_argument("no joint positions");
  auto points = *robot.joints;
  points.push_back(robot.tcp);
  return points;
}

/// Orthogonal distance from the keypoint to the link.
Point3 closest_point_on_link(const Point3 &keypoint, const Point3 &start,
                             const Point3 &end) {
  const Point3 link = subtract(end, start);
  const Point3 to_keypoint = subtract(keypoint, start);
  const double length_squared = dot(link, link);
  // 0 = start, 1 = end. Some links have no length.
  const double along =
      length_squared > 0
          ? std::clamp(dot(to_keypoint, link) / length_squared, 0.0, 1.0)
          : 0.0;
  return {start[0] + along * link[0], start[1] + along * link[1],
          start[2] + along * link[2]};
}

/// The point on any of the robot's links closest to the keypoint.
/// @param robot Base, joints and TCP in order. Each neighbor pair is a link.
Point3 closest_point_on_robot(const Point3 &keypoint,
                              const std::vector<Point3> &robot) {
  Point3 closest = robot.front();
  for (std::size_t i = 1; i < robot.size(); ++i) {
    const Point3 on_link =
        closest_point_on_link(keypoint, robot[i - 1], robot[i]);
    if (distance(keypoint, on_link) < distance(keypoint, closest))
      closest = on_link;
  }
  return closest;
}

} // namespace

std::optional<ClosestPoints>
closest_points(const WorldRobot &robot,
               const std::vector<WorldDetections> &camera_detections,
               std::int64_t oldest_ns) {
  const auto points = robot_points(robot);
  std::optional<ClosestPoints> closest;
  for (const auto &detections : camera_detections) {
    if (detections.timestamp_ns < oldest_ns)
      continue;
    for (const auto &person : detections.persons)
      for (const auto &keypoint : person.keypoints) {
        const Point3 on_robot = closest_point_on_robot(keypoint.point, points);
        const double meters = distance(keypoint.point, on_robot);
        if (!closest || meters < closest->meters)
          closest = ClosestPoints{meters, keypoint.point, on_robot};
      }
  }
  return closest;
}
