#include "detections.hpp"

#include <utility>

void LatestDetections::update(const WorldDetections &detections) {
  const auto locked = lock();
  by_serial_[detections.serial] = detections;
}

std::vector<WorldDetections> LatestDetections::copy() const {
  const auto locked = lock();
  std::vector<WorldDetections> all;
  all.reserve(by_serial_.size());
  for (const auto &[serial, detections] : by_serial_)
    all.push_back(detections);
  return all;
}

WorldDetections detection_to_world(const comm::DetectionTelegram &telegram,
                                   const Transform &camera_to_world) {
  WorldDetections detections{telegram.serial(),
                             telegram.sequence(),
                             telegram.timestamp_ns(),
                             telegram.calibration_valid(),
                             {}};
  detections.persons.reserve(static_cast<std::size_t>(telegram.persons_size()));
  for (const auto &person : telegram.persons()) {
    WorldPerson world;
    world.keypoints.reserve(static_cast<std::size_t>(person.keypoints_size()));
    for (const auto &keypoint : person.keypoints()) {
      const auto &p = keypoint.point();
      world.keypoints.push_back(
          {keypoint.index(), apply(camera_to_world, {p.x(), p.y(), p.z()})});
    }
    detections.persons.push_back(std::move(world));
  }
  return detections;
}

DetectionPoller::DetectionPoller(std::uint16_t port,
                                 const std::vector<CameraConfig> &cameras,
                                 Warn warn)
    : receiver_(port), warn_(std::move(warn)) {
  for (const auto &camera : cameras)
    camera_to_world_.emplace(camera.serial, camera.camera_to_world);
}

std::optional<WorldDetections>
DetectionPoller::poll(std::chrono::milliseconds timeout) {
  if (!validate_datagram(receiver_.poll(last_telegram_, timeout)))
    return std::nullopt;
  update_state();
  return detection_to_world(last_telegram_,
                            camera_to_world_.at(last_telegram_.serial()));
}

std::uint64_t DetectionPoller::lost(const std::string &serial) const {
  const auto state = cameras_.find(serial);
  return state == cameras_.end() ? 0 : state->second.lost;
}

bool DetectionPoller::validate_datagram(const comm::PollResult &result) {
  const std::string &serial = last_telegram_.serial();

  const auto is_present = [&] {
    return result.status != comm::ReceiveStatus::Timeout;
  };
  const auto is_whole = [&] {
    if (result.status == comm::ReceiveStatus::Ok)
      return true;
    warn_once(std::string("datagram ") + comm::to_string(result.status));
    return false;
  };
  const auto is_intact = [&] {
    if (result.ok())
      return true;
    warn_once(std::string("datagram ") + comm::to_string(result.error));
    return false;
  };
  const auto is_known_camera = [&] {
    if (camera_to_world_.count(serial) != 0)
      return true;
    warn_once("camera " + serial +
              " is not in CAMERA_SERIALS, dropping its telegrams");
    return false;
  };
  // False for a duplicate or one reordered by UDP.
  const auto is_newer = [&] {
    const auto cam_state = cameras_.find(serial);
    return cam_state == cameras_.end() ||
           last_telegram_.timestamp_ns() > cam_state->second.timestamp_ns;
  };
  // Only warns, the telegram is still the camera's newest.
  const auto check_sequence = [&] {
    const auto cam_state = cameras_.find(serial);
    if (cam_state == cameras_.end())
      return;
    auto &state = cam_state->second;
    const auto sequence = last_telegram_.sequence();
    if (sequence <= state.sequence) {
      // Newer capture with a lower sequence: cam_node restarted.
      warn_once("camera " + serial + " restarted, sequence reset");
    } else if (sequence > state.sequence + 1) {
      state.lost += sequence - state.sequence - 1;
      warn_once("camera " + serial + " is losing telegrams");
    }
  };

  // In this order, each check relies on the ones before it.
  if (!is_present() || !is_whole() || !is_intact() || !is_known_camera() ||
      !is_newer())
    return false;

  check_sequence();
  if (!last_telegram_.calibration_valid())
    warn_once("camera " + serial + " reports its calibration invalid");
  return true;
}

void DetectionPoller::update_state() {
  auto &last = cameras_[last_telegram_.serial()];
  last.timestamp_ns = last_telegram_.timestamp_ns();
  last.sequence = last_telegram_.sequence();
}

void DetectionPoller::warn_once(const std::string &problem) {
  if (warned_.insert(problem).second)
    warn_("Telegram: " + problem);
}
