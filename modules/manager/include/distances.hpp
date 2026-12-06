#pragma once

// Distances between people and robots, in the world frame.

#include "detections.hpp"
#include "robot_pose.hpp"

#include <cstdint>
#include <optional>
#include <vector>

/// @brief Smallest distance from any person's keypoint to the robot, meters.
/// @details
/// - Checks every robot link.
/// - Robot and body thickness are not subtracted.
/// @param oldest_ns Captures older than this are ignored. Unix epoch.
/// @return std::nullopt if there are no keypoints.
/// @throws std::invalid_argument if the robot has no joint positions.
std::optional<double>
smallest_distance(const WorldRobot &robot,
                  const std::vector<WorldDetections> &cameras,
                  std::int64_t oldest_ns);
