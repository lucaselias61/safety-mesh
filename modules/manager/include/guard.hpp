#pragma once

#include "config.hpp"
#include "logger.hpp"
#include "robot_pose.hpp"

#include <comm/ads.hpp>

#include <chrono>
#include <optional>
#include <string>

/// @brief Guards one robot. One per robot, not thread-safe.
/// @details For now it only reads the robot's pose and logs it.
class Guard {
public:
  struct Options {
    std::string manager_ams_net_id;
    std::chrono::milliseconds ads_timeout;
    std::chrono::milliseconds stale_after; // See RobotPosePoller.
  };

  /// @param robot Must outlive the guard, like logger.
  Guard(const RobotConfig &robot, Options options, Logger &logger);

  // The poller refers to the client, so a guard must stay in place.
  Guard(const Guard &) = delete;
  Guard &operator=(const Guard &) = delete;

  /// @brief Reads the robot's pose and logs it in the world frame.
  /// @details Errors warn once and are retried on the next poll.
  void poll();

private:
  const RobotConfig &robot_;
  Options options_;
  Logger &logger_;
  // Recreated after ADS errors. Client before poller, which refers to it.
  std::optional<comm::AdsClient> client_;
  std::optional<RobotPosePoller> poller_;
  bool failing_ = false; // Warned once until the next good poll.
};
