#pragma once

// Config loading for the manager and its tools: robot and camera files, JSON.

#include "kinematics.hpp"
#include "transform.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

/// Where a robot's ST_RobotPose is read over ADS.
struct PlcConfig {
  std::string ip;
  std::string net_id;
  std::uint16_t port;
  std::string symbol;
};

/// Model name and DH table, from the robot file.
struct RobotModel {
  std::string name;
  /// std::nullopt while any DH value is null in the file.
  std::optional<std::vector<DhJoint>> dh;
};

/// One robot, from config/robots/<file>.json.
struct RobotConfig {
  std::string id;
  RobotModel model;
  PlcConfig plc;
  /// Maps a point in the robot base frame to the world frame.
  Transform base_to_world;
};

/// Pose of one camera in the world (board) frame, from cam_node calibrate.
struct CameraConfig {
  std::string serial;
  /// Maps a point in the color camera frame (x right, y down, z forward) to
  /// the world frame.
  Transform camera_to_world;
  double reprojection_error_px;
  std::chrono::system_clock::time_point estimated_at;
};

struct ManagerConfig {
  std::vector<CameraConfig> cameras;
  std::vector<RobotConfig> robots;
};

/// @brief Loads the robot and camera files of a config directory.
/// @param serials Cameras to load. Each needs a pose file.
/// @details
/// - robots/*.json: {id, model, plc: {ip, net_id, port, symbol},
///   base_to_world, joints}. One file per robot.
/// - cameras/<serial>.json: pose files from cam_node calibrate --out.
/// - A missing robots folder means no robots.
/// @throws std::runtime_error naming the file, if any file is invalid, a
/// camera has no pose file or two robots share an id.
ManagerConfig load_manager_config(const std::filesystem::path &directory,
                                  const std::vector<std::string> &serials);

/// Sizes of what the manager draws in Rerun, from config/rerun.json. Meters.
struct RerunConfig {
  float joint_radius_m;   // Robot joint.
  float link_radius_m;    // Robot link.
  float tcp_radius_m;     // Robot TCP.
  float closest_radius_m; // Line to the closest person.
};

/// @brief Loads config/rerun.json.
/// @throws std::runtime_error naming the file, if it is missing, invalid or a
/// radius is not positive.
RerunConfig load_rerun_config(const std::filesystem::path &path);

/// @return The value of the env var, or "" if unset.
std::string env(const char *var_name);

/// @brief Parses a JSON file.
/// @throws std::runtime_error if it cannot be opened, nlohmann::json's
/// parse_error if it is not valid JSON.
nlohmann::json load_json(const std::filesystem::path &path);

/// @return CAMERA_SERIALS, split at the commas.
/// @throws std::runtime_error if unset or empty.
std::vector<std::string> camera_serials();

/// @return MANAGER_AMS_NET_ID, the AMS Net ID of this machine. Must match the
/// static route on the PLC.
/// @throws std::runtime_error if unset or empty.
std::string manager_ams_net_id();

/// @return MANAGER_PORT, the UDP port manager listens on for telegrams from
/// cam_node.
/// @throws std::runtime_error if unset or not a port from 1 to 65535.
std::uint16_t manager_port();

/// Run command settings.
struct RunSettings {
  std::filesystem::path config_dir = "config"; // MANAGER_CONFIG_DIR
  double rate_hz = 50.0;                       // MANAGER_RATE_HZ
  std::chrono::milliseconds stale_after{500};  // MANAGER_STALE_MS
  std::chrono::milliseconds ads_timeout{100};  // MANAGER_ADS_TIMEOUT_MS
};

/// @brief Reads the optional env vars of RunSettings.
/// @throws std::runtime_error if a value is invalid.
RunSettings run_settings();

/// @brief Reads a 4x4 rigid transform written as rows.
/// @param name Key name for error messages, e.g. "camera_to_world".
/// @throws std::runtime_error if not 4x4, the last row is not 0 0 0 1 or the
/// rotation is not a proper rotation.
Transform parse_transform(const nlohmann::json &rows, const std::string &name);

/// @brief Loads a camera pose file written by `cam_node calibrate --out`.
/// @param expected_serial Serial the file must belong to.
/// @throws std::runtime_error if the file cannot be read, a key is missing,
/// the serial differs, the last row is not 0 0 0 1 or the rotation is not a
/// proper rotation.
CameraConfig load_camera_config(const std::filesystem::path &path,
                                const std::string &expected_serial);
