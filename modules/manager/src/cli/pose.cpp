#include "cli.hpp"
#include "config.hpp"
#include "robot_pose.hpp"
#include "shutdown.hpp"

#include <comm/ads.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

/// @throws std::runtime_error listing the robot ids if none has this id.
const RobotConfig &find_robot(const std::vector<RobotConfig> &robots,
                              const std::string &id) {
  std::vector<std::string> ids;
  for (const auto &robot : robots) {
    if (robot.id == id)
      return robot;
    ids.push_back(robot.id);
  }
  throw std::runtime_error("No robot " + id + " in robots/. Robots: " +
                           fmt::format("{}", fmt::join(ids, ", ")));
}

/// The PLC values as sent: millimeters and degrees in the robot base.
std::string pose_line(const RobotPose &pose, std::uint32_t step, bool stale) {
  return fmt::format("cycle {:>10} +{:<3} tcp [{:7.1f}] mm  abc [{:6.1f}] deg  "
                     "joints [{:6.1f}] deg{}",
                     pose.cycle, step, fmt::join(pose.tcp_position, " "),
                     fmt::join(pose.tcp_orientation, " "),
                     fmt::join(pose.joints, " "), stale ? "  STALE" : "");
}

void pose(const std::string &id) {
  const RunSettings settings = run_settings();
  // No camera serials: only the robots are loaded.
  const ManagerConfig config = load_manager_config(settings.config_dir, {});
  const RobotConfig &robot = find_robot(config.robots, id);
  const comm::AdsConfig ads{robot.plc.ip, robot.plc.net_id, robot.plc.port,
                            manager_ams_net_id(), settings.ads_timeout};

  // In a terminal each poll overwrites the line. Else one line per poll.
  const bool terminal = isatty(STDOUT_FILENO) != 0;
  const auto show = [terminal](const std::string &text) {
    if (terminal)
      fmt::print("\r\033[K{}", text); // Back to the start, clear the line.
    else
      fmt::print("{}\n", text);
    std::fflush(stdout);
  };

  fmt::print("Robot {}: {} ({}) port {}, symbol {}\n", robot.id, ads.plc_ip,
             ads.plc_net_id, ads.plc_port, robot.plc.symbol);
  const auto period = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::duration<double>(1.0 / settings.rate_hz));
  auto next = std::chrono::steady_clock::now();
  std::optional<std::uint32_t> previous_cycle;
  // Recreated after ADS errors, so it survives PLC restarts and cable pulls.
  // Client before poller, which refers to it.
  std::optional<comm::AdsClient> client;
  std::optional<RobotPosePoller> poller;

  while (!shutdown_requested) {
    try {
      if (!poller) {
        client.emplace(ads);
        poller.emplace(*client, robot.plc.symbol, settings.stale_after);
      }
      const RobotPose pose = poller->poll();
      const std::uint32_t step =
          previous_cycle ? pose.cycle - *previous_cycle : 0;
      previous_cycle = pose.cycle;
      show(pose_line(pose, step, poller->is_stale()));
    } catch (const comm::AdsError &error) {
      show(std::string("ADS failed, reconnecting: ") + error.what());
      poller.reset();
      client.reset();
      previous_cycle.reset();
    }
    // Don't try to catch up after a slow reconnect.
    next = std::max(next + period, std::chrono::steady_clock::now());
    std::this_thread::sleep_until(next);
  }
  if (terminal)
    fmt::print("\n");
}

} // namespace

void pose_cmd(CLI::App &app) {
  // The callback owns the id beyond command registration.
  auto id = std::make_shared<std::string>();
  auto *command = app.add_subcommand(
      "pose", "Show a robot's pose from its PLC on one line until Ctrl+C");
  command->add_option("--id", *id, "Robot id, from its file in robots/")
      ->required();
  command->callback([id] { pose(*id); });
}
