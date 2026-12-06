#include "guard.hpp"

#include "distances.hpp"
#include "shutdown.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <thread>
#include <utility>

namespace {

/// Unix epoch time this long ago, like WorldDetections::timestamp_ns.
std::int64_t ago_ns(std::chrono::milliseconds age) {
  const auto time = std::chrono::system_clock::now() - age;
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             time.time_since_epoch())
      .count();
}

} // namespace

Guard::Guard(const RobotConfig &robot, Options options, Logger &logger)
    : robot_(robot), options_(std::move(options)), logger_(logger) {}

void Guard::run(const LatestDetections &latest,
                std::chrono::nanoseconds period) {
  auto next = std::chrono::steady_clock::now();
  while (!shutdown_requested) {
    poll(latest);
    // Don't try to catch up after a slow reconnect.
    next = std::max(next + period, std::chrono::steady_clock::now());
    std::this_thread::sleep_until(next);
  }
}

void Guard::poll(const LatestDetections &latest) {
  try {
    if (!poller_) {
      client_.emplace(
          comm::AdsConfig{robot_.plc.ip, robot_.plc.net_id, robot_.plc.port,
                          options_.manager_ams_net_id, options_.ads_timeout});
      poller_.emplace(*client_, robot_.plc.symbol, options_.stale_after);
    }
    const RobotPose pose = poller_->poll();
    const WorldRobot robot = robot_to_world(robot_, pose, poller_->is_stale());
    logger_.robot(robot);
    if (!robot.stale) {
      const auto distance =
          smallest_distance(robot, latest.copy(), ago_ns(options_.stale_after));
      if (distance)
        logger_.distance(robot.id, *distance);
    }
    if (poll_failing_)
      logger_.info("Robot " + robot_.id + ": reading again");
    poll_failing_ = false;
  } catch (const std::exception &error) {
    if (!poll_failing_)
      logger_.warn("Robot " + robot_.id + ": " + error.what() +
                   "; retrying every poll");
    poll_failing_ = true;
    // ADS errors may leave the connection broken. Others are data errors.
    if (dynamic_cast<const comm::AdsError *>(&error)) {
      poller_.reset();
      client_.reset();
    }
  }
}
