#include "worker.hpp"
#include "camera.hpp"
#include "frames.hpp"
#include "geometry.hpp"
#include "pipeline.hpp"
#include "shutdown.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

/// @return 3D poses of the detections. Empty if the frameset has no depth.
/// @throws std::invalid_argument if the depth frame is not Z16.
std::vector<geometry::Detection3D>
poses_in_3d(const Frames &frames, const std::vector<Detection2D> &detections,
            const geometry::Calibration &calibration) {
  std::vector<geometry::Detection3D> poses;
  const auto depth = frames.get_depth_frame();
  if (!depth)
    return poses;
  const auto timestamp = capture_time(frames.get_color_frame());
  poses.reserve(detections.size());
  for (const auto &detection : detections)
    poses.push_back(
        geometry::detection_in_3d(detection, depth, calibration, timestamp));
  return poses;
}

/// @return One telegram for the manager.
/// - protocol_version and sequence are left to comm::TelegramSender.
/// - Keypoints without a 3D point are left out. Person with none is still
///   sent.
comm::DetectionTelegram
to_detection_telegram(const std::string &serial,
                      std::chrono::system_clock::time_point timestamp,
                      const std::vector<geometry::Detection3D> &poses) {
  comm::DetectionTelegram telegram;
  telegram.set_serial(serial);
  telegram.set_timestamp_ns(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          timestamp.time_since_epoch())
          .count());
  // TODO: false once the IMU check sees the camera move.
  telegram.set_calibration_valid(true);

  for (const auto &pose : poses) {
    auto *person = telegram.add_persons();
    for (std::size_t i = 0; i < pose.keypoints.size(); ++i) {
      const auto &point = pose.keypoints[i].point;
      if (!point)
        continue;
      auto *keypoint = person->add_keypoints();
      keypoint->set_index(static_cast<std::uint32_t>(i));
      keypoint->mutable_point()->set_x(point->x);
      keypoint->mutable_point()->set_y(point->y);
      keypoint->mutable_point()->set_z(point->z);
    }
  }
  return telegram;
}

} // namespace

void Worker::run() {
  pipeline_.start();
  running_ = true;
  // Color and depth always stream, so the pipeline has their calibration.
  if (!pipeline_.calibration()) {
    stop();
    throw std::runtime_error(
        "No color and depth calibration. Both must stream.");
  }
  // A copy: stop() clears the pipeline's.
  const geometry::Calibration calibration = *pipeline_.calibration();
  logger_.calibration(calibration);
  int retry_count = 0;
  // logger_.frame() can't time itself, so each frame reports the previous one.
  auto log_time = std::chrono::steady_clock::duration::zero();

  try {
    while (running_ && !shutdown_requested) {
      const auto wait_start = std::chrono::steady_clock::now();
      auto frames = pipeline_.get_frames();
      const auto frames_ready = std::chrono::steady_clock::now();
      if (!frames) {
        logger_.warn("No frames received, retrying...");
        if (++retry_count >= 5) {
          logger_.error("Max retry count reached");
          break;
        }
        continue;
      }
      const auto color = frames.get_color_frame();
      std::vector<Detection2D> detections = engine_->detect(color);
      const auto detected = std::chrono::steady_clock::now();
      const auto poses = poses_in_3d(frames, detections, calibration);
      const auto deprojected = std::chrono::steady_clock::now();
      submit(frames, poses);
      const CamNodeTimings timings{
          frames_ready - wait_start, detected - frames_ready,
          deprojected - detected, log_time, frame_age(color)};
      logger_.frame(frames, detections, poses, timings);
      log_time = std::chrono::steady_clock::now() - deprojected;
      retry_count = 0; // Reset retry count on successful detection
    }
  } catch (...) {
    logger_.error("Stopping worker...");
    stop();
    throw;
  }
  stop();
}

void Worker::submit(const Frames &frames,
                    const std::vector<geometry::Detection3D> &poses) {
  if (!telegram_)
    return;
  const auto result = telegram_->send(to_detection_telegram(
      cam_.get_serial(), capture_time(frames.get_color_frame()), poses));
  if (result == last_send_)
    return;
  if (result == comm::SendResult::sent)
    logger_.info("Telegram sending again");
  else
    logger_.warn(std::string("Telegram: ") + comm::to_string(result));
  last_send_ = result;
}

void Worker::stop() {
  if (!running_) {
    return;
  }
  pipeline_.stop();
  running_ = false;
}

bool Worker::is_running() const { return running_; }
