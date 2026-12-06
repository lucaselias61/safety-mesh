// Checks load_manager_config and load_rerun_config on files written to a temp
// folder.

#include "config.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

namespace fs = std::filesystem;

const char *const identity =
    "[[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]";

std::string robot_json(const std::string &id = "robot_1",
                       const std::string &a_m = "0.025",
                       const std::string &base_to_world = identity) {
  return R"({"id": ")" + id + R"(", "model": "arm",
    "plc": {"ip": "10.0.0.2", "net_id": "10.0.0.2.1.1", "port": 852,
            "symbol": "GVL.stRobotPose"},
    "base_to_world": )" +
         base_to_world + R"(,
    "joints": [{"name": "A1", "a_m": )" +
         a_m + R"(, "alpha_deg": 0, "d_m": 0.4,
                "theta_offset_deg": 0, "min_deg": null, "max_deg": null}]})";
}

const char *const camera_json = R"({
  "serial": "1234", "estimated_at": "2025-11-18T03:12:45Z", "frames": 30,
  "corners": 24, "reprojection_error_px": 0.2,
  "camera_to_world": [[1, 0, 0, 0.5], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]
})";

void write(const fs::path &path, const std::string &text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << text;
}

/// Fresh config folder with these robot files and camera 1234.
fs::path config_dir(const std::vector<std::string> &robots,
                    bool with_camera = true) {
  const auto dir = fs::temp_directory_path() / "manager_config_test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  for (std::size_t i = 0; i < robots.size(); ++i)
    write(dir / "robots" / ("robot_" + std::to_string(i) + ".json"), robots[i]);
  if (with_camera)
    write(dir / "cameras" / "1234.json", camera_json);
  return dir;
}

bool rejects(const fs::path &dir, const std::string &serial = "1234") {
  try {
    load_manager_config(dir, {serial});
  } catch (const std::runtime_error &) {
    return true;
  }
  return false;
}

void set(const char *name, const char *value) {
  if (value)
    setenv(name, value, 1);
  else
    unsetenv(name);
}

void test_run_settings() {
  for (const char *name : {"MANAGER_CONFIG_DIR", "MANAGER_RATE_HZ",
                           "MANAGER_STALE_MS", "MANAGER_ADS_TIMEOUT_MS"})
    set(name, nullptr);
  set("MANAGER_CONFIG_DIR", ".");
  auto settings = run_settings();
  CHECK(settings.rate_hz == 50.0);
  CHECK(settings.stale_after.count() == 500);
  CHECK(settings.ads_timeout.count() == 100);

  set("MANAGER_RATE_HZ", "20");
  set("MANAGER_STALE_MS", "300");
  set("MANAGER_ADS_TIMEOUT_MS", "20");
  settings = run_settings();
  CHECK(settings.rate_hz == 20.0);
  CHECK(settings.stale_after.count() == 300);
  CHECK(settings.ads_timeout.count() == 20);

  for (const char *rate : {"0", "fast", "50hz", "2000"}) {
    set("MANAGER_RATE_HZ", rate);
    try {
      run_settings();
      CHECK(false);
    } catch (const std::runtime_error &) {
    }
  }
  set("MANAGER_RATE_HZ", nullptr);

  set("MANAGER_CONFIG_DIR", "no_such_folder");
  try {
    run_settings();
    CHECK(false);
  } catch (const std::runtime_error &) {
  }
  set("MANAGER_CONFIG_DIR", nullptr);
}

void test_valid() {
  const auto config = load_manager_config(config_dir({robot_json()}), {"1234"});
  CHECK(config.cameras.size() == 1);
  CHECK(config.cameras[0].serial == "1234");
  CHECK(config.cameras[0].camera_to_world[0][3] == 0.5);
  CHECK(config.robots.size() == 1);
  const auto &robot = config.robots[0];
  CHECK(robot.id == "robot_1");
  CHECK(robot.plc.port == 852);
  CHECK(robot.plc.symbol == "GVL.stRobotPose");
  CHECK(robot.model.name == "arm");
  CHECK(robot.model.dh.has_value());
  if (robot.model.dh) {
    CHECK(robot.model.dh->size() == 1);
    CHECK((*robot.model.dh)[0].a_m == 0.025);
    CHECK((*robot.model.dh)[0].d_m == 0.4);
  }
}

void test_empty() {
  // No robots/ folder and no cameras: nothing to load.
  const auto config = load_manager_config(config_dir({}, false), {});
  CHECK(config.robots.empty());
  CHECK(config.cameras.empty());
}

void test_null_dh() {
  // Null DH values load, without kinematics.
  const auto config = load_manager_config(
      config_dir({robot_json("robot_1", "null")}), {"1234"});
  CHECK(!config.robots[0].model.dh.has_value());
}

void test_invalid() {
  // Not a rotation.
  CHECK(rejects(config_dir({robot_json(
      "robot_1", "0",
      "[[2, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]")})));
  // Missing key.
  CHECK(rejects(config_dir({R"({"id": "robot_1"})"})));
  // Same id twice.
  CHECK(rejects(config_dir({robot_json(), robot_json()})));
  // Camera file named after another serial.
  const auto dir = config_dir({});
  fs::rename(dir / "cameras" / "1234.json", dir / "cameras" / "5678.json");
  CHECK(rejects(dir, "5678"));
  // Camera without a pose file.
  CHECK(rejects(config_dir({robot_json()}), "9999"));
}

void test_rerun() {
  const auto dir = config_dir({});
  write(dir / "rerun.json", R"({"joint_radius_m": 0.03, "link_radius_m": 0.015,
    "tcp_radius_m": 0.02, "closest_radius_m": 0.005})");
  const RerunConfig sizes = load_rerun_config(dir / "rerun.json");
  CHECK(sizes.joint_radius_m == 0.03f && sizes.closest_radius_m == 0.005f);

  const auto rejects_rerun = [&dir](const std::string &text) {
    write(dir / "rerun.json", text);
    try {
      load_rerun_config(dir / "rerun.json");
    } catch (const std::runtime_error &) {
      return true;
    }
    return false;
  };
  // Missing key.
  CHECK(rejects_rerun(R"({"joint_radius_m": 0.03})"));
  // Not positive.
  CHECK(rejects_rerun(R"({"joint_radius_m": 0, "link_radius_m": 0.015,
    "tcp_radius_m": 0.02, "closest_radius_m": 0.005})"));
  // Missing file.
  bool missing_rejected = false;
  try {
    load_rerun_config(dir / "missing.json");
  } catch (const std::runtime_error &) {
    missing_rejected = true;
  }
  CHECK(missing_rejected);
}

} // namespace

int main() {
  test_valid();
  test_empty();
  test_null_dh();
  test_invalid();
  test_run_settings();
  test_rerun();
  if (failures > 0) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("config tests passed\n");
  return 0;
}
