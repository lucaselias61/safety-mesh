#pragma once

#include "config.hpp"
#include "detections.hpp"
#include "logger.hpp"
#include "robot_pose.hpp"

#include <comm/ads.hpp>

#include <chrono>
#include <optional>
#include <string>

/// @brief Guards one robot. One per robot, each used by a single thread.
/// @details For now it only logs the robot's pose and the closest person.
class Guard {
public:
  struct Options {
    std::string manager_ams_net_id;
    std::chrono::milliseconds ads_timeout;
    std::chrono::milliseconds stale_after; // For the robot and people.
  };

  /// @param robot Must outlive the guard, like logger.
  Guard(const RobotConfig &robot, Options options, Logger &logger);

  // The poller refers to the client, so a guard must stay in place.
  Guard(const Guard &) = delete;
  Guard &operator=(const Guard &) = delete;

  /// @brief Polls the robot every period until shutdown. Not thread-safe.
  /// @details Each poll reads the robot's pose and logs it, the distance to
  /// the closest person and the timings.
  /// - Errors warn once and are retried on the next poll.
  /// - No distance if the robot's pose is stale. People seen longer than
  ///   stale_after ago are ignored.
  void run(const LatestDetections &latest, std::chrono::nanoseconds period);

private:
  using Clock = std::chrono::steady_clock;

  const RobotConfig &robot_;
  Options options_;
  Logger &logger_;
  // Recreated after ADS errors. Client before poller, which refers to it.
  std::optional<comm::AdsClient> client_;
  std::optional<RobotPosePoller> poller_;
  bool poll_failing_ = false; // Warned once until the next good poll.
};
