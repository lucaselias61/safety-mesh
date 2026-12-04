#include "run.hpp"
#include "config.hpp"
#include "detections.hpp"
#include "guard.hpp"
#include "logger.hpp"
#include "shutdown.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <memory>
#include <string>
#include <string_view>

namespace {

struct Options {
  std::string config_dir = "config";
  double rate_hz = 10.0;
  int stale_ms = 500;
  int timeout_ms = 100;
};

/// Receives telegrams until the deadline or a shutdown request.
void receive_until(DetectionPoller &detection_poller,
                   std::chrono::steady_clock::time_point deadline,
                   Logger &logger) {
  while (!shutdown_requested) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline)
      return;
    const auto wait =
        std::chrono::ceil<std::chrono::milliseconds>(deadline - now);
    if (const auto detections = detection_poller.poll(wait))
      logger.detections(*detections);
  }
}

void run(const Options &options) {
  Logger logger = Logger::from_env();
  const ManagerConfig config =
      load_manager_config(options.config_dir, camera_serials());
  const Guard::Options guard_options{
      manager_ams_net_id(), std::chrono::milliseconds(options.timeout_ms),
      std::chrono::milliseconds(options.stale_ms)};
  logger.cameras(config.cameras);
  DetectionPoller detection_poller(
      manager_port(), config.cameras,
      [&logger](std::string_view message) { logger.warn(message); });
  logger.info(fmt::format("Receiving telegrams on UDP port {}",
                          detection_poller.port()));

  std::deque<Guard> guards; // A deque never moves its elements.
  for (const auto &robot : config.robots) {
    if (!robot.model.dh)
      logger.warn(fmt::format("Robot {}: DH values of {} are not set; logging "
                              "the TCP only",
                              robot.id, robot.model.name));
    guards.emplace_back(robot, guard_options, logger);
  }

  const auto period = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::duration<double>(1.0 / options.rate_hz));
  auto next = std::chrono::steady_clock::now();
  while (!shutdown_requested) {
    for (auto &guard : guards)
      guard.poll();
    next += period;
    // Don't try to catch up after a slow reconnect.
    next = std::max(next, std::chrono::steady_clock::now());
    receive_until(detection_poller, next, logger);
  }
}

} // namespace

void run_cmd(CLI::App &app) {
  // The callback owns these options beyond command registration.
  auto options = std::make_shared<Options>();
  auto *command = app.add_subcommand(
      "run", "Log camera poses and robots in the world frame until stopped");
  command
      ->add_option("--config-dir", options->config_dir,
                   "Folder with robots/ and cameras/")
      ->capture_default_str()
      ->check(CLI::ExistingDirectory);
  command->add_option("--rate", options->rate_hz, "Robot polls per second")
      ->capture_default_str()
      ->check(CLI::Range(0.1, 1000.0));
  command
      ->add_option("--stale-ms", options->stale_ms,
                   "Mark a robot stale if its PLC cycle stops this long")
      ->capture_default_str()
      ->check(CLI::PositiveNumber);
  command
      ->add_option("--timeout-ms", options->timeout_ms, "ADS request timeout")
      ->capture_default_str()
      ->check(CLI::PositiveNumber);
  command->callback([options] { run(*options); });
}
