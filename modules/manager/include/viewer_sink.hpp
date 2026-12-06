#pragma once

// Rerun builds only (MANAGER_WITH_RERUN).

#include "distances.hpp"
#include "logger.hpp"
#include "transform.hpp"

#include <viewer_connection.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace viewer {

/// Pose of a child frame (e.g. a camera) in its parent (the world).
rerun::Transform3D transform(const Transform &child_to_parent);

/// Radius of a robot joint, in meters.
inline constexpr float joint_radius_m = 0.03f;
/// Radius of a robot link, in meters.
inline constexpr float link_radius_m = 0.015f;
/// Radius of the robot TCP, in meters.
inline constexpr float tcp_radius_m = 0.02f;
/// Radius of the line to the closest person, in meters.
inline constexpr float closest_radius_m = 0.005f;

} // namespace viewer

/// @brief Rerun output of the manager, in the world frame.
/// @details
/// - cams/<serial>: static camera pose. cam_node logs under the same path, so
/// its images, point clouds and keypoints move into the world.
/// - robots/<id>: joints, links and TCP every poll.
/// - robots/<id>/closest_points: line to the closest person, with its length.
class ViewerSink {
public:
  explicit ViewerSink(
      std::unique_ptr<rerun_logger::ViewerConnection> connection);

  void cameras(const std::vector<CameraConfig> &cameras);
  void robot(const WorldRobot &state);
  void closest_points(const std::string &robot_id,
                      const std::optional<ClosestPoints> &closest);

private:
  std::unique_ptr<rerun_logger::ViewerConnection> viewer_;
  std::int64_t frame_index_ = 0;
};
