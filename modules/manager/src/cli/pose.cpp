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
#include <cstddef>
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

/// Joints and TCP in the world frame, meters. One line each.
std::vector<std::string> world_lines(const RobotConfig &robot,
                                     const RobotPose &pose, std::uint32_t step,
                                     bool stale) {
  const WorldRobot world = robot_to_world(robot, pose, stale);
  // Both set when the robot file has DH values, which pose() checks.
  if (!robot.model.dh || !world.joints)
    throw std::invalid_argument("no DH values for robot " + robot.id);
  const auto &dh = *robot.model.dh;
  const auto &joints = *world.joints;
  std::vector<std::string> lines{
      fmt::format("cycle {:>10} +{:<3} world frame, m{}", pose.cycle, step,
                  stale ? "  STALE" : "")};
  // Base, then the end of each DH link.
  for (std::size_t i = 0; i < joints.size(); ++i)
    lines.push_back(fmt::format("{:<5} [{:7.3f}]",
                                i == 0 ? "base" : dh[i - 1].name,
                                fmt::join(joints[i], " ")));
  lines.push_back(
      fmt::format("{:<5} [{:7.3f}]", "TCP", fmt::join(world.tcp, " ")));
  return lines;
}

/// @brief Shows lines in place of the ones shown last.
/// @details Outside a terminal, appends them instead.
class Display {
public:
  explicit Display(bool terminal) : terminal_(terminal) {}

  void show(const std::vector<std::string> &lines) {
    if (terminal_ && shown_ > 0)
      fmt::print("\033[{}A\r\033[J", shown_);
    for (const auto &line : lines)
      fmt::print("{}\n", line);
    shown_ = lines.size();
    std::fflush(stdout);
  }

private:
  bool terminal_;
  std::size_t shown_ = 0;
};

void pose(const std::string &id, bool world) {
  const RunSettings settings = run_settings();
  // No camera serials: only the robots are loaded.
  const ManagerConfig config = load_manager_config(settings.config_dir, {});
  const RobotConfig &robot = find_robot(config.robots, id);
  if (world && !robot.model.dh)
    throw std::runtime_error("--world needs the DH values for robot " + id +
                             "'s file");
  const comm::AdsConfig ads{robot.plc.ip, robot.plc.net_id, robot.plc.port,
                            manager_ams_net_id(), settings.ads_timeout};

  // In a terminal each poll overwrites the last one.
  Display display(isatty(STDOUT_FILENO) != 0);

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
      const bool stale = poller->is_stale();
      display.show(world ? world_lines(robot, pose, step, stale)
                         : std::vector{pose_line(pose, step, stale)});
    } catch (const comm::AdsError &error) {
      display.show({std::string("ADS failed, reconnecting: ") + error.what()});
      poller.reset();
      client.reset();
      previous_cycle.reset();
    }
    // Don't try to catch up after a slow reconnect.
    next = std::max(next + period, std::chrono::steady_clock::now());
    std::this_thread::sleep_until(next);
  }
}

} // namespace

void pose_cmd(CLI::App &app) {
  struct Options {
    std::string id;
    bool world = false;
  };
  // The callback owns these options beyond command registration.
  auto options = std::make_shared<Options>();
  auto *command = app.add_subcommand(
      "pose", "Show a robot's pose from its PLC in place until Ctrl+C");
  command->add_option("--id", options->id, "Robot id, from its file in robots/")
      ->required();
  command->add_flag("--world", options->world,
                    "Joints and TCP in the world frame, meters");
  command->callback([options] { pose(options->id, options->world); });
}
