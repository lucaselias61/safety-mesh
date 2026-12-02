// cam_node settings: config file paths, the settings structs and their loaders.
// - Env vars come from .env through Compose. See .env.example.
// - Files are in config/, mounted at config::DIR.
#pragma once

#include "engines/tensorrt/tensorrt_builder.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

using Path = std::filesystem::path;

namespace config {

// Path in the container. Compose mounts config/ here.
inline const Path DIR = "/opt/cam_node/config";
inline const Path STREAMS = DIR / "streams.json";
inline const Path PRESETS_DIR = DIR / "presets";
inline const Path DEPTH_PRESET =
    PRESETS_DIR / "depth_high_accuracy_preset.json";

// Backend when ENGINE_BACKEND is unset: the one this build has.
// - Not inline: the value differs between the two targets.
#ifdef CAM_NODE_WITH_TENSORRT
constexpr const char *DEFAULT_BACKEND = "tensorrt";
#else
constexpr const char *DEFAULT_BACKEND = "opencv_dnn";
#endif

} // namespace config

struct CameraConfig {
  std::string serial;
  bool enabled;
};

// One stream, from load_stream_configs.
struct StreamConfig {
  std::string name; // SDK stream name: "Color" or "Depth".
  int width;
  int height;
  int fps;
  std::string format; // SDK format name, such as "RGB8" or "Z16".
};

struct EngineConfig {
  std::string backend;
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
  float square_size;      // Meters.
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

// Settings from env vars.
// - Every function throws std::runtime_error naming the variable that is
//   missing or invalid. An empty value counts as missing.

/// Camera settings. serial is CAMERA_SERIAL, empty to use the only camera.
CameraConfig load_camera_config();

/// MANAGER_HOST, optional. MANAGER_PORT, required with a host.
TelegramConfig load_telegram_config();

/// Engine settings. ENGINE_BACKEND is optional, default_backend if unset.
/// - The default argument is evaluated in the caller, so it follows the
///   caller's build.
EngineConfig load_engine_config(
    const std::string &default_backend = config::DEFAULT_BACKEND);

// Settings from files.

/// @brief Color and depth streams, always both, color first.
/// @param path Streams file. Tests pass their own.
/// @throws std::runtime_error naming the file and the field if missing or
/// invalid.
std::vector<StreamConfig>
load_stream_configs(const Path &path = config::STREAMS);

/// @brief ChArUco board from JSON.
/// @details Fields: rows, columns, square_size_m, marker_size_m, dictionary.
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
