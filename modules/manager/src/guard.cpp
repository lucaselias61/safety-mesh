#include "guard.hpp"

#include <exception>
#include <utility>

Guard::Guard(const RobotConfig &robot, Options options, Logger &logger)
    : robot_(robot), options_(std::move(options)), logger_(logger) {}

void Guard::poll() {
  try {
    if (!poller_) {
      client_.emplace(
          comm::AdsConfig{robot_.plc.ip, robot_.plc.net_id, robot_.plc.port,
                          options_.manager_ams_net_id, options_.ads_timeout});
      poller_.emplace(*client_, robot_.plc.symbol, options_.stale_after);
    }
    const RobotPose pose = poller_->poll();
    logger_.robot(robot_to_world(robot_, pose, poller_->is_stale()));
    if (failing_)
      logger_.info("Robot " + robot_.id + ": reading again");
    failing_ = false;
  } catch (const std::exception &error) {
    if (!failing_)
      logger_.warn("Robot " + robot_.id + ": " + error.what() +
                   "; retrying every poll");
    failing_ = true;
    // ADS errors may leave the connection broken. Others are data errors.
    if (dynamic_cast<const comm::AdsError *>(&error)) {
      poller_.reset();
      client_.reset();
    }
  }
}
