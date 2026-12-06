// Live test of reading every robot's pose from its PLC, as manager run does.
// - Robots from MANAGER_CONFIG_DIR/robots, default config/robots.
// - Needs MANAGER_AMS_NET_ID and a static route on each PLC for this host.
// Robots are tested one after another. Steps print PASS or FAIL with the
// robot id. A failed step that later steps depend on ends that robot's test.
// Exit code 1 if any step failed or there is no robot file.

#include "config.hpp"
#include "robot_pose.hpp"

#include <comm/ads.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

using namespace std::chrono_literals;

// How long the PLC has to write a new pose.
constexpr auto update_window = 1s;

int passed = 0;
int failed = 0;

/// Ends the current step with message if condition is false.
void require(bool condition, const std::string &message) {
  if (!condition)
    throw std::runtime_error(message);
}

/// Runs one step and prints PASS or FAIL. @return True if it passed.
bool step(const std::string &robot_id, const std::string &name,
          const std::function<void()> &body) {
  try {
    body();
    std::printf("PASS %s: %s\n", robot_id.c_str(), name.c_str());
    ++passed;
    return true;
  } catch (const std::exception &error) {
    std::printf("FAIL %s: %s: %s\n", robot_id.c_str(), name.c_str(),
                error.what());
    ++failed;
    return false;
  }
}

double distance(const Point3 &a, const Point3 &b) {
  return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) +
                   (a[1] - b[1]) * (a[1] - b[1]) +
                   (a[2] - b[2]) * (a[2] - b[2]));
}

void test_robot(const RobotConfig &robot, const RunSettings &settings,
                const std::string &manager_net_id) {
  const std::string &id = robot.id;
  std::optional<comm::AdsClient> client;
  if (!step(id, "connect to " + robot.plc.ip, [&] {
        client.emplace(comm::AdsConfig{robot.plc.ip, robot.plc.net_id,
                                       robot.plc.port, manager_net_id,
                                       settings.ads_timeout});
      }))
    return;

  RobotPosePoller poller(*client, robot.plc.symbol, settings.stale_after);
  RobotPose first;
  if (!step(id, "read " + robot.plc.symbol, [&] { first = poller.poll(); }))
    return;

  step(id, "pose updates", [&] {
    const auto deadline = std::chrono::steady_clock::now() + update_window;
    while (poller.poll().cycle == first.cycle) {
      require(std::chrono::steady_clock::now() < deadline,
              "cycle stayed at " + std::to_string(first.cycle) +
                  " for 1 s. Is the PLC program running?");
      std::this_thread::sleep_for(10ms);
    }
  });

  step(id, "pose in the world", [&] {
    require(robot.model.dh.has_value(), "DH values not set in the robot file");
    const WorldRobot world = robot_to_world(robot, first, false);
    // Close to the tool length if the DH values match the robot.
    std::printf("     TCP [%.3f %.3f %.3f] m, last joint to TCP %.3f m\n",
                world.tcp[0], world.tcp[1], world.tcp[2],
                distance(world.joints->back(), world.tcp));
  });
}

} // namespace

int main() try {
  const RunSettings settings = run_settings();
  // No camera serials: only the robots are loaded.
  const ManagerConfig config = load_manager_config(settings.config_dir, {});
  const std::string manager_net_id = manager_ams_net_id();
  if (config.robots.empty()) {
    std::printf("FAIL no robot files in %s/robots\n",
                settings.config_dir.string().c_str());
    return 1;
  }
  for (const auto &robot : config.robots)
    test_robot(robot, settings, manager_net_id);
  std::printf("%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
} catch (const std::exception &error) {
  std::printf("FAIL %s\n", error.what());
  return 1;
}
