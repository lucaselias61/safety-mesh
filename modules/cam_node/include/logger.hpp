#pragma once

#include "engines/engine.hpp"
#include "frames.hpp"
#include "geometry.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// Durations of one Worker loop iteration.
struct CamNodeTimings {
  std::chrono::steady_clock::duration wait;      // Waiting for the frameset.
  std::chrono::steady_clock::duration detect;    // Engine inference.
  std::chrono::steady_clock::duration deproject; // 3D keypoints from depth.
  std::chrono::steady_clock::duration log;       // Logger output duration.
  std::chrono::system_clock::duration age;       // Capture to 3D keypoints.
};

/// Least to most severe.
enum class LogLevel : std::uint8_t { debug, info, warn, error };

/// @return The matching level, or std::nullopt if unknown.
std::optional<LogLevel> parse_log_level(std::string_view text);

class ViewerSink;

/// @brief cam_node's single logging front end: decides what goes where.
/// @details Text at or above the level: debug/info to stdout, warn/error to
/// stderr. Frames and calibration also go to Rerun if set up. Not thread-safe.
class Logger {
public:
  /// Text only, no viewer.
  explicit Logger(LogLevel level = LogLevel::info);

  /// @brief Reads LOG_LEVEL (default info), RERUN_HOST, RERUN_PORT and
  /// CAM_NODE_RERUN_MAX_FPS.
  /// @details Bad values warn and fall back. The viewer never stops the camera.
  static Logger from_env(const std::string &serial);

  Logger(Logger &&) noexcept;
  Logger &operator=(Logger &&) noexcept;
  ~Logger();

  bool enabled(LogLevel level) const { return level >= level_; }

  void debug(std::string_view message) const {
    write(LogLevel::debug, message);
  }
  void info(std::string_view message) const { write(LogLevel::info, message); }
  void warn(std::string_view message) const { write(LogLevel::warn, message); }
  void error(std::string_view message) const {
    write(LogLevel::error, message);
  }

  /// Logs camera models. Call after each pipeline start.
  void calibration(const geometry::Calibration &calibration);

  /// Logs a frameset with its detections, their 3D poses and timings.
  void frame(const Frames &frames, const std::vector<Detection2D> &detections,
             const std::vector<geometry::Detection3D> &poses,
             const CamNodeTimings &timings);

private:
  void write(LogLevel level, std::string_view message) const;

  /// Defined in logger.cpp, where ViewerSink is complete.
  struct ViewerDeleter {
    void operator()(ViewerSink *viewer) const;
  };

  LogLevel level_;
  std::unique_ptr<ViewerSink, ViewerDeleter> viewer_; // nullptr: no viewer.
};
