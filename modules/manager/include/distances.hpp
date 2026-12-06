#pragma once

// Distances between people and robots, in the world frame.

#include "detections.hpp"
#include "robot_pose.hpp"

#include <cstdint>
#include <optional>
#include <vector>

/// The closest pair of points between people and a robot, world frame.
struct ClosestPoints {
  double meters;
  Point3 person; // The person's keypoint.
  Point3 robot;  // The closest point on the robot's links.
};

/// @brief Finds the closest person-robot points.
/// @details
/// - Checks every robot link.
/// - Robot and body thickness are not subtracted.
/// @param oldest_ns Captures older than this are ignored. Unix epoch.
/// @return std::nullopt if there are no keypoints.
/// @throws std::invalid_argument if the robot has no joint positions.
std::optional<ClosestPoints>
closest_points(const WorldRobot &robot,
               const std::vector<WorldDetections> &camera_detections,
               std::int64_t oldest_ns);
