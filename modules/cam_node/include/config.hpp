// cam_node settings: config file paths, the settings structs and their loaders.
// - Env vars come from .env through Compose. See .env.example.
// - Files are in config::dir(). Models are in config::models_dir().
#pragma once

#include "engines/tensorrt/tensorrt_builder.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

using Path = std::filesystem::path;

namespace config {

// Config folder. CAM_NODE_CONFIG_DIR, default ./config.
// - Compose sets it to /opt/cam_node/config, where config/ is mounted.
Path dir();
// Models folder. CAM_NODE_MODELS_DIR, default ./models.
// - Compose sets it to /opt/cam_node/models, where models/ is mounted.
Path models_dir();

inline Path streams() { return dir() / "streams.json"; }
inline Path inference() { return dir() / "inference.json"; }
inline Path rerun() { return dir() / "rerun.json"; }
inline Path depth_preset() {
  return dir() / "presets" / "depth_high_accuracy_preset.json";
}

} // namespace config

struct CameraConfig {
  std::string serial;
};

// One stream, from load_stream_configs.
struct StreamConfig {
  std::string name; // SDK stream name: "Color" or "Depth".
  int width;
  int height;
  int fps;
  std::string format; // SDK format name, such as "RGB8" or "Z16".
};

// From the inference file. The backend follows the build.
struct EngineConfig {
  std::string model_path;
  double confidence_threshold;
  double nms_threshold;
  int input_size;
  Precision precision = Precision::fp32; // Optional. Default fp32.
};

// Manager address for the telegram. Empty host means no telegram.
struct TelegramConfig {
  std::string host;
  std::uint16_t port;
};

// Real ChArUco board. Must match exactly.
struct CharucoConfig {
  int rows;               // Squares along Y.
  int columns;            // Squares along X.
  float square_size;      // Meters. Millimeters in the file.
  float marker_size;      // Meters. Smaller than square_size.
  std::string dictionary; // DICT_<N>X<N>_<count>, N 4 to 7, count 50 to 1000.
};

// Limits for calibrate. Without a file the defaults apply.
struct CalibrationThresholds {
  // Share of corners a frame must show.
  double min_corner_share_per_frame = 0.75;
  // Share of frames a corner must be seen in.
  double min_frame_share_per_corner = 0.9;
  // Share of corners needed to solve.
  double min_corners_share_to_solve = 0.9;
  // RMS pixels a frame's corners may be from their mean over earlier frames.
  // More means the camera or board moved.
  double max_corner_shift_px = 1.0;
};

// What cam_node draws in Rerun, from the rerun file.
struct RerunConfig {
  float keypoint_3d_radius_m;
  float limb_3d_radius_m;
  double depth_color_range_m; // Far end of the depth colormap.
};

/// Camera settings. serial is CAM_NODE_CAMERA_SERIAL, required.
CameraConfig load_camera_config();

/// MANAGER_HOST, optional. MANAGER_PORT, required with a host.
TelegramConfig load_telegram_config();

// Throws std::runtime_error naming the file and the field if missing or
// invalid, or if the model file does not exist.
EngineConfig load_engine_config(const Path &path = config::inference());

/// @brief Rerun drawing settings.
/// @throws std::runtime_error field if missing orinvalid.
RerunConfig load_rerun_config(const Path &path = config::rerun());

/// @brief Color and depth streams, always both, color first.
/// @param path Streams file. Tests pass their own.
/// @throws std::runtime_error naming the file and the field if missing or
/// invalid.
std::vector<StreamConfig>
load_stream_configs(const Path &path = config::streams());

/// @brief ChArUco board from JSON.
/// @details Fields: rows, columns, square_size_mm, marker_size_mm, dictionary.
/// @throws std::runtime_error if the file cannot be read or is invalid.
CharucoConfig load_charuco_config(const Path &path);

/// @brief Calibration thresholds from JSON. Missing fields keep the defaults.
/// @throws std::runtime_error if the file cannot be read, is invalid or has an
/// unknown field.
CalibrationThresholds load_calibration_thresholds(const Path &path);

/// @brief Checks a board. load_charuco_config and world_pose::Estimator call
/// it.
/// @throws std::invalid_argument naming the problem.
void validate_charuco_config(const CharucoConfig &board);
