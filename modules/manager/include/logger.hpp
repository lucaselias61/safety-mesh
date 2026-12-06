#pragma once

#include "config.hpp"
#include "detections.hpp"
#include "distances.hpp"
#include "robot_pose.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// Durations of one Guard poll.
struct GuardTimings {
  std::chrono::steady_clock::duration idle; // Sleep before this poll.
  std::chrono::steady_clock::duration read; // ADS read of the robot pose.
  std::chrono::steady_clock::duration log;  // Output of the previous poll.
  /// Start of the previous poll to this one. std::nullopt on the first.
  std::optional<std::chrono::steady_clock::duration> period;
  /// Oldest camera capture used, to now. std::nullopt without fresh cameras.
  std::optional<std::chrono::system_clock::duration> people_age;
};

/// Least to most severe.
enum class LogLevel : std::uint8_t { debug, info, warn, error };

/// @return The matching level, or std::nullopt if unknown.
std::optional<LogLevel> parse_log_level(std::string_view text);

class ViewerSink;

/// @brief The manager's single logging front end: decides what goes where.
/// @details Text at or above the level: debug/info to stdout, warn/error to
/// stderr. Camera poses and robots also go to Rerun if set up.
/// Thread-safe, except moving it.
class Logger {
public:
  /// Text only, no viewer.
  explicit Logger(LogLevel level = LogLevel::info);

  /// @brief Reads LOG_LEVEL (default info), RERUN_HOST and RERUN_PORT.
  /// @param config_dir rerun.json sets the drawing sizes.
  /// @details Bad values warn and fall back. The viewer never stops the
  /// manager.
  static Logger from_env(const std::filesystem::path &config_dir);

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

  /// Logs each camera's pose in the world. Call once after loading.
  void cameras(const std::vector<CameraConfig> &cameras);

  /// Sets up the robots Rerun plots.
  void robots(const std::vector<RobotConfig> &robots);

  /// Logs one robot poll.
  void robot(const WorldRobot &state);

  /// @brief Logs the closest points between a robot and any person.
  /// @details std::nullopt clears the last one in Rerun.
  void closest_points(const std::string &robot_id,
                      const std::optional<ClosestPoints> &closest);

  /// Logs one robot poll's timings. Rerun only.
  void timings(const std::string &robot_id, const GuardTimings &timings);

  /// Logs one camera's telegram, in the world frame.
  void detections(const WorldDetections &detections);

private:
  void write(LogLevel level, std::string_view message) const;

  /// Defined in logger.cpp, where ViewerSink is complete.
  struct ViewerDeleter {
    void operator()(ViewerSink *viewer) const;
  };

  LogLevel level_;
  std::unique_ptr<ViewerSink, ViewerDeleter> viewer_; // nullptr: no viewer.
};
