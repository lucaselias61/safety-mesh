#pragma once

// Rerun builds only (MANAGER_WITH_RERUN).

#include "config.hpp"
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

} // namespace viewer

/// @brief Rerun output of the manager, in the world frame.
/// @details
/// - cams/<serial>: static camera pose. cam_node logs under the same path, so
/// its images, point clouds and keypoints move into the world.
/// - robots/<id>: joints, links and TCP every poll.
/// - robots/<id>/closest_points: line to the closest person, with its length.
class ViewerSink {
public:
  ViewerSink(std::unique_ptr<rerun_logger::ViewerConnection> connection,
             RerunConfig sizes);

  void cameras(const std::vector<CameraConfig> &cameras);
  void robot(const WorldRobot &state);
  void closest_points(const std::string &robot_id,
                      const std::optional<ClosestPoints> &closest);

private:
  std::unique_ptr<rerun_logger::ViewerConnection> viewer_;
  RerunConfig sizes_;
  std::int64_t frame_index_ = 0;
};
