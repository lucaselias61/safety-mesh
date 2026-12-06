#pragma once

// People from cam_node telegrams, in the world frame.

#include "config.hpp"
#include "transform.hpp"

#include <comm/telegram.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

struct WorldKeypoint {
  std::uint32_t index; // COCO joint, 0 = nose ... 16 = right ankle.
  Point3 point;        // World frame, meters.
};

struct WorldPerson {
  std::vector<WorldKeypoint> keypoints;
};

/// One camera capture in the world frame.
struct WorldDetections {
  std::string serial;
  std::uint64_t sequence;
  std::int64_t timestamp_ns; // Capture time, Unix epoch.
  bool calibration_valid;
  std::vector<WorldPerson> persons;
};

/// Last detections of each camera. Thread-safe.
class LatestDetections {
public:
  /// Replaces the camera's last detections.
  void update(const WorldDetections &detections);

  /// @return A copy, one entry per camera.
  std::vector<WorldDetections> copy() const;

private:
  /// Locked until the returned object is destroyed.
  [[nodiscard]] std::lock_guard<std::mutex> lock() const {
    return std::lock_guard<std::mutex>(mutex_);
  }

  mutable std::mutex mutex_;
  std::map<std::string, WorldDetections> by_serial_;
};

/// Moves a telegram's keypoints from its camera frame to the world.
WorldDetections detection_to_world(const comm::DetectionTelegram &telegram,
                                   const Transform &camera_to_world);

/// @brief Receives telegrams from the cameras in CAMERA_SERIALS.
/// @details
/// - Drops bad datagrams, unknown cameras and stale telegrams.
/// - Not thread-safe.
class DetectionPoller {
public:
  using Warn = std::function<void(std::string_view)>;

  /// @throws std::runtime_error if the port cannot be bound.
  DetectionPoller(std::uint16_t port, const std::vector<CameraConfig> &cameras,
                  Warn warn);

  /// The bound local port.
  std::uint16_t port() const { return receiver_.port(); }

  /// @brief Waits up to timeout for one telegram.
  /// @return std::nullopt on timeout or a dropped datagram.
  std::optional<WorldDetections> poll(std::chrono::milliseconds timeout);

  /// Telegrams lost from this camera, from gaps in its sequence.
  std::uint64_t lost(const std::string &serial) const;

private:
  /// Last telegram used from one camera.
  struct CameraState {
    std::int64_t timestamp_ns;
    std::uint64_t sequence;
    std::uint64_t lost = 0;
  };

  /// @brief Checks the received datagram in last_telegram_ and counts lost
  /// ones.
  /// @return False if it must be dropped.
  bool validate_datagram(const comm::PollResult &result);

  /// Saves last_telegram_ as its camera's last state.
  void update_state();

  void warn_once(const std::string &problem);

  comm::TelegramReceiver receiver_;
  std::map<std::string, Transform> camera_to_world_; // By serial.
  std::map<std::string, CameraState> cameras_;       // By serial.
  std::set<std::string> warned_;
  Warn warn_;
  comm::DetectionTelegram last_telegram_; // Reused between polls.
};
