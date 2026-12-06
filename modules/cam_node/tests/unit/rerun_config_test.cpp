// Rerun file loading. No camera, no viewer.

#include "config.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

const Path path =
    std::filesystem::temp_directory_path() / "rerun_config_test.json";

RerunConfig load(const std::string &json) {
  std::ofstream(path) << json;
  return load_rerun_config(path);
}

bool rejects(const std::string &json) {
  try {
    load(json);
  } catch (const std::runtime_error &) {
    return true;
  }
  return false;
}

void test_valid() {
  const auto config = load(R"({"keypoint_3d_radius_m": 0.1,
    "limb_3d_radius_m": 0.05, "depth_color_range_m": 6})");
  CHECK(config.keypoint_3d_radius_m == 0.1f);
  CHECK(config.limb_3d_radius_m == 0.05f);
  CHECK(config.depth_color_range_m == 6.0);
}

void test_shipped_file() {
  // config/rerun.json, through CAM_NODE_CONFIG_DIR from CMake.
  setenv("CAM_NODE_CONFIG_DIR", CAM_NODE_CONFIG_DIR, 1);
  load_rerun_config();
}

void test_invalid() {
  // Missing field.
  CHECK(rejects(R"({"keypoint_3d_radius_m": 0.1, "limb_3d_radius_m": 0.05})"));
  // Not positive.
  CHECK(rejects(R"({"keypoint_3d_radius_m": 0, "limb_3d_radius_m": 0.05,
    "depth_color_range_m": 6})"));
  // Not a number.
  CHECK(rejects(R"({"keypoint_3d_radius_m": "big", "limb_3d_radius_m": 0.05,
    "depth_color_range_m": 6})"));
  // Unknown field, usually a typo.
  CHECK(rejects(R"({"keypoint_3d_radius_m": 0.1, "limb_3d_radius_m": 0.05,
    "depth_color_range_m": 6, "tcp_radius_m": 0.02})"));
  // Not an object.
  CHECK(rejects("[]"));
  // Missing file.
  std::filesystem::remove(path);
  bool missing_rejected = false;
  try {
    load_rerun_config(path);
  } catch (const std::runtime_error &) {
    missing_rejected = true;
  }
  CHECK(missing_rejected);
}

} // namespace

int main() {
  test_valid();
  test_invalid();
  try {
    test_shipped_file();
  } catch (const std::exception &error) {
    std::printf("FAIL shipped rerun.json: %s\n", error.what());
    ++failures;
  }
  if (failures > 0) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("rerun config tests passed\n");
  return 0;
}
