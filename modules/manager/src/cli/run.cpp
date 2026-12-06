#include "cli.hpp"
#include "config.hpp"
#include "detections.hpp"
#include "guard.hpp"
#include "logger.hpp"
#include "shutdown.hpp"

#include <fmt/format.h>

#include <chrono>
#include <deque>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

/// Receives telegrams into latest until shutdown.
void receive_detections(DetectionPoller &detection_poller,
                        LatestDetections &latest, Logger &logger) {
  // The timeout only limits how late a shutdown is noticed.
  constexpr std::chrono::milliseconds timeout{100};
  while (!shutdown_requested) {
    if (const auto detections = detection_poller.poll(timeout)) {
      latest.update(*detections);
      logger.detections(*detections);
    }
  }
}

/// Stops and joins its threads when destroyed, also after an exception.
struct Threads {
  std::vector<std::thread> threads;

  Threads() = default;
  Threads(const Threads &) = delete;
  Threads &operator=(const Threads &) = delete;
  ~Threads() {
    shutdown_requested = true;
    for (auto &thread : threads)
      thread.join();
  }
};

void run() {
  const RunSettings settings = run_settings();
  Logger logger = Logger::from_env(settings.config_dir);
  const ManagerConfig config =
      load_manager_config(settings.config_dir, camera_serials());
  for (const auto &robot : config.robots)
    if (!robot.model.dh)
      throw std::runtime_error("Robot " + robot.id + ": DH values of " +
                               robot.model.name +
                               " are not set in its robot file");
  const Guard::Options guard_options{manager_ams_net_id(), settings.ads_timeout,
                                     settings.stale_after};
  logger.cameras(config.cameras);
  logger.robots(config.robots);
  DetectionPoller detection_poller(
      manager_port(), config.cameras,
      [&logger](std::string_view message) { logger.warn(message); });
  logger.info(fmt::format("Receiving telegrams on UDP port {}",
                          detection_poller.port()));

  std::deque<Guard> guards; // A deque never moves its elements.
  for (const auto &robot : config.robots) {
    guards.emplace_back(robot, guard_options, logger);
  }

  const auto period = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::duration<double>(1.0 / settings.rate_hz));
  LatestDetections latest;
  Threads guard_threads; // Last, so it stops before what its threads use.
  guard_threads.threads.reserve(guards.size());
  for (auto &guard : guards)
    guard_threads.threads.emplace_back(
        [&guard, &latest, period] { guard.run(latest, period); });
  receive_detections(detection_poller, latest, logger);
}

} // namespace

void run_cmd(CLI::App &app) {
  app.add_subcommand("run", "Log robots and the closest people until stopped")
      ->callback(run);
}
