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

/// Distance from a point to the closest spot on the line from start to end.
double distance_to_link(const Point3 &point, const Point3 &start,
                        const Point3 &end) {
  const Point3 link = subtract(end, start);
  const Point3 to_point = subtract(point, start);
  const double length_squared = dot(link, link);
  // 0 = start, 1 = end. Some links have no length.
  const double along =
      length_squared > 0
          ? std::clamp(dot(to_point, link) / length_squared, 0.0, 1.0)
          : 0.0;
  const Point3 gap =
      subtract(to_point, {along * link[0], along * link[1], along * link[2]});
  return std::sqrt(dot(gap, gap));
}

/// Base, joints and TCP in order.
std::vector<Point3> robot_points(const WorldRobot &robot) {
  if (!robot.joints)
    throw std::invalid_argument(
        "no joint positions, the DH values are not set");
  auto points = *robot.joints;
  points.push_back(robot.tcp);
  return points;
}

double distance_to_robot(const Point3 &point,
                         const std::vector<Point3> &robot) {
  double smallest = distance_to_link(point, robot.front(), robot.front());
  for (std::size_t i = 1; i < robot.size(); ++i)
    smallest =
        std::min(smallest, distance_to_link(point, robot[i - 1], robot[i]));
  return smallest;
}

} // namespace

std::optional<double>
smallest_distance(const WorldRobot &robot,
                  const std::vector<WorldDetections> &cameras,
                  std::int64_t oldest_ns) {
  const auto points = robot_points(robot);
  std::optional<double> smallest;
  for (const auto &detections : cameras) {
    if (detections.timestamp_ns < oldest_ns)
      continue;
    for (const auto &person : detections.persons)
      for (const auto &keypoint : person.keypoints) {
        const double distance = distance_to_robot(keypoint.point, points);
        smallest = std::min(smallest.value_or(distance), distance);
      }
  }
  return smallest;
}
