#include "logger.hpp"

#ifdef MANAGER_WITH_RERUN
#include "viewer_sink.hpp"
#endif

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

/// One message at a time, from any thread.
std::mutex output_mutex;

} // namespace

std::optional<LogLevel> parse_log_level(std::string_view text) {
  if (text == "debug")
    return LogLevel::debug;
  if (text == "info")
    return LogLevel::info;
  if (text == "warn")
    return LogLevel::warn;
  if (text == "error")
    return LogLevel::error;
  return std::nullopt;
}

void Logger::ViewerDeleter::operator()(
    [[maybe_unused]] ViewerSink *viewer) const {
#ifdef MANAGER_WITH_RERUN
  delete viewer;
#endif
  // Without Rerun, no ViewerSink is ever created.
}

Logger::Logger(LogLevel level) : level_(level) {}
Logger::Logger(Logger &&) noexcept = default;
Logger &Logger::operator=(Logger &&) noexcept = default;
Logger::~Logger() = default;

Logger
Logger::from_env([[maybe_unused]] const std::filesystem::path &config_dir) {
  Logger logger;
  const std::string level_text = env("LOG_LEVEL");
  if (!level_text.empty()) {
    if (const auto level = parse_log_level(level_text))
      logger.level_ = *level;
    else
      logger.warn("LOG_LEVEL must be debug, info, warn or error, got '" +
                  level_text + "'; using info");
  }

#ifdef MANAGER_WITH_RERUN
  try {
    if (const auto settings = rerun_logger::settings_from_env()) {
      const RerunConfig sizes = load_rerun_config(config_dir / "rerun.json");
      // Empty root: the manager logs cams/<serial> and robots/<id>.
      auto connection = rerun_logger::ViewerConnection::connect(*settings, "");
      logger.info("Logging to Rerun at " + connection->url());
      logger.viewer_.reset(new ViewerSink(std::move(connection), sizes));
    }
  } catch (const std::exception &e) {
    logger.warn(std::string("Rerun: ") + e.what() + "; not logging");
  }
#else
  if (!env("RERUN_HOST").empty())
    logger.warn("RERUN_HOST is set, but the manager was built without Rerun "
                "(-DMANAGER_RERUN=OFF)");
#endif
  return logger;
}

void Logger::write(LogLevel level, std::string_view message) const {
  if (!enabled(level))
    return;
  const std::lock_guard lock(output_mutex);
  auto &out = level >= LogLevel::warn ? std::cerr : std::cout;
  out << message << '\n';
}

void Logger::cameras(const std::vector<CameraConfig> &cameras) {
#ifdef MANAGER_WITH_RERUN
  if (viewer_) {
    const std::lock_guard lock(output_mutex);
    viewer_->cameras(cameras);
  }
#endif
  for (const auto &camera : cameras) {
    const auto &t = camera.camera_to_world;
    info(fmt::format("Camera {} at [{:.3f} {:.3f} {:.3f}] m, "
                     "reprojection {:.3f} px",
                     camera.serial, t[0][3], t[1][3], t[2][3],
                     camera.reprojection_error_px));
  }
}

void Logger::robots(const std::vector<RobotConfig> &robots) {
#ifdef MANAGER_WITH_RERUN
  if (viewer_) {
    const std::lock_guard lock(output_mutex);
    viewer_->robots(robots);
  }
#endif
  for (const auto &robot : robots)
    info(fmt::format("Robot {} ({}) at PLC {} port {}", robot.id,
                     robot.model.name, robot.plc.ip, robot.plc.port));
}

void Logger::robot(const WorldRobot &state) {
#ifdef MANAGER_WITH_RERUN
  if (viewer_) {
    const std::lock_guard lock(output_mutex);
    viewer_->robot(state);
  }
#endif
  if (!enabled(LogLevel::debug))
    return;
  debug(fmt::format("Robot {} cycle {} tcp [{:.3f}] m{}", state.id, state.cycle,
                    fmt::join(state.tcp, " "), state.stale ? " STALE" : ""));
}

void Logger::closest_points(const std::string &robot_id,
                            const std::optional<ClosestPoints> &closest) {
#ifdef MANAGER_WITH_RERUN
  if (viewer_) {
    const std::lock_guard lock(output_mutex);
    viewer_->closest_points(robot_id, closest);
  }
#endif
  if (!closest || !enabled(LogLevel::debug))
    return;
  debug(fmt::format("Robot {}: closest person {:.2f} m", robot_id,
                    closest->meters));
}

void Logger::timings([[maybe_unused]] const std::string &robot_id,
                     [[maybe_unused]] const GuardTimings &timings) {
#ifdef MANAGER_WITH_RERUN
  if (viewer_) {
    const std::lock_guard lock(output_mutex);
    viewer_->timings(robot_id, timings);
  }
#endif
}

void Logger::detections(const WorldDetections &detections) {
  if (!enabled(LogLevel::debug))
    return;
  debug(
      fmt::format("Camera {} #{}: {} persons{}", detections.serial,
                  detections.sequence, detections.persons.size(),
                  detections.calibration_valid ? "" : " CALIBRATION INVALID"));
}
