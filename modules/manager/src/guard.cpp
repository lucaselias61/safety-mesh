#include "guard.hpp"

#include "distances.hpp"
#include "shutdown.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace {

/// Unix epoch time this long ago, like WorldDetections::timestamp_ns.
std::int64_t ago_ns(std::chrono::milliseconds age) {
  const auto time = std::chrono::system_clock::now() - age;
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             time.time_since_epoch())
      .count();
}

/// @brief Age of the oldest capture at or after oldest_ns.
/// @return std::nullopt if no camera is that fresh.
std::optional<std::chrono::system_clock::duration>
oldest_capture_age(const std::vector<WorldDetections> &camera_detections,
                   std::int64_t oldest_ns) {
  std::optional<std::int64_t> oldest_used;
  for (const auto &detections : camera_detections)
    if (detections.timestamp_ns >= oldest_ns)
      oldest_used = std::min(oldest_used.value_or(detections.timestamp_ns),
                             detections.timestamp_ns);
  if (!oldest_used)
    return std::nullopt;
  const std::chrono::system_clock::time_point capture{
      std::chrono::duration_cast<std::chrono::system_clock::duration>(
          std::chrono::nanoseconds(*oldest_used))};
  return std::chrono::system_clock::now() - capture;
}

} // namespace

Guard::Guard(const RobotConfig &robot, Options options, Logger &logger)
    : robot_(robot), options_(std::move(options)), logger_(logger) {}

void Guard::run(const LatestDetections &latest,
                std::chrono::nanoseconds period) {
  // Each poll reports the previous one's.
  auto log_time = Clock::duration::zero();
  auto idle_time = Clock::duration::zero();
  std::optional<Clock::time_point> last_start;
  auto next = Clock::now();

  while (!shutdown_requested) {
    const auto start = Clock::now();
    std::optional<Clock::duration> since_last;
    if (last_start)
      since_last = start - *last_start;
    last_start = start;
    try {
      if (!poller_) {
        client_.emplace(
            comm::AdsConfig{robot_.plc.ip, robot_.plc.net_id, robot_.plc.port,
                            options_.manager_ams_net_id, options_.ads_timeout});
        poller_.emplace(*client_, robot_.plc.symbol, options_.stale_after);
      }
      const RobotPose pose = poller_->poll();
      const auto read = Clock::now();
      const WorldRobot robot =
          robot_to_world(robot_, pose, poller_->is_stale());
      const auto cameras = latest.copy();
      const std::int64_t oldest_ns = ago_ns(options_.stale_after);
      // Stale robot: no person, so Rerun drops the last line.
      const std::optional<ClosestPoints> closest =
          robot.stale ? std::nullopt
                      : closest_points(robot, cameras, oldest_ns);
      const GuardTimings timings{idle_time, read - start, log_time, since_last,
                                 oldest_capture_age(cameras, oldest_ns)};

      const auto start_logging = Clock::now();
      logger_.robot(robot);
      logger_.closest_points(robot.id, closest);
      logger_.timings(robot.id, timings);
      log_time = Clock::now() - start_logging;
      if (poll_failing_)
        logger_.info("Robot " + robot_.id + ": reading again");
      poll_failing_ = false;
    } catch (const std::exception &error) {
      if (!poll_failing_)
        logger_.warn("Robot " + robot_.id + ": " + error.what() +
                     "; retrying every poll");
      poll_failing_ = true;
      log_time = Clock::duration::zero();
      // ADS errors may leave the connection broken. Others are data errors.
      if (dynamic_cast<const comm::AdsError *>(&error)) {
        poller_.reset();
        client_.reset();
      }
    }
    // Don't try to catch up after a slow reconnect.
    const auto idle_start = Clock::now();
    next = std::max(next + period, idle_start);
    std::this_thread::sleep_until(next);
    idle_time = Clock::now() - idle_start;
  }
}
