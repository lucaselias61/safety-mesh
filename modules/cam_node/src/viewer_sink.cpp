#include "viewer_sink.hpp"

#include "frames.hpp"
#include <colors.hpp>

#include <fmt/format.h>

#include <array>
#include <chrono>
#include <utility>

namespace viewer {

using rerun_logger::RerunColors;

rerun::Pinhole pinhole(const rs2_intrinsics &intrinsics) {
  // Column-major 3x3 projection matrix.
  const std::array<float, 9> image_from_camera{
      intrinsics.fx,  0.0f,           0.0f, //
      0.0f,           intrinsics.fy,  0.0f, //
      intrinsics.ppx, intrinsics.ppy, 1.0f};
  return rerun::Pinhole(rerun::components::PinholeProjection(image_from_camera))
      .with_resolution(intrinsics.width, intrinsics.height)
      .with_camera_xyz(rerun::components::ViewCoordinates::RDF);
}

rerun::Transform3D transform(const rs2_extrinsics &extrinsics) {
  std::array<float, 9> rotation{}; // rs2 rotation is column-major too.
  for (std::size_t i = 0; i < rotation.size(); ++i)
    rotation[i] = extrinsics.rotation[i];
  return rerun::Transform3D::from_translation_mat3x3(
      rerun::components::Translation3D(extrinsics.translation),
      rerun::components::TransformMat3x3(rotation));
}

std::int64_t capture_time_ns(const rs2::frame &frame) {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             capture_time(frame).time_since_epoch())
      .count();
}

std::optional<rerun::ColorModel> color_model(rs2_format format) {
  switch (format) {
  case RS2_FORMAT_RGB8:
    return rerun::ColorModel::RGB;
  case RS2_FORMAT_BGR8:
    return rerun::ColorModel::BGR;
  case RS2_FORMAT_RGBA8:
    return rerun::ColorModel::RGBA;
  case RS2_FORMAT_BGRA8:
    return rerun::ColorModel::BGRA;
  default:
    return std::nullopt;
  }
}

bool is_packed(const rs2::video_frame &frame) {
  return frame.get_stride_in_bytes() ==
         frame.get_width() * frame.get_bytes_per_pixel();
}

rerun::Image color_image(const rs2::video_frame &frame,
                         rerun::ColorModel model) {
  const auto width = static_cast<std::uint32_t>(frame.get_width());
  const auto height = static_cast<std::uint32_t>(frame.get_height());
  // get_data_size() is unreliable for some sources; use the geometry.
  const auto size = static_cast<std::size_t>(frame.get_stride_in_bytes()) *
                    static_cast<std::size_t>(height);
  return rerun::Image(
      rerun::Collection<std::uint8_t>::borrow(frame.get_data(), size),
      {width, height}, model, rerun::ChannelDatatype::U8);
}

rerun::DepthImage depth_image(const rs2::depth_frame &frame, double range_m) {
  const auto width = static_cast<std::uint32_t>(frame.get_width());
  const auto height = static_cast<std::uint32_t>(frame.get_height());
  // get_units() is meters per unit; Rerun wants units per meter.
  const double units_per_meter = 1.0 / frame.get_units();
  // Fixed colormap range, in raw depth units for Rerun.
  return rerun::DepthImage(static_cast<const std::uint16_t *>(frame.get_data()),
                           {width, height})
      .with_meter(static_cast<float>(units_per_meter))
      .with_depth_range(
          rerun::components::ValueRange({0.0, range_m * units_per_meter}));
}

rerun::Boxes2D boxes(const std::vector<Detection2D> &detections) {
  std::vector<rerun::Vec2D> mins;
  std::vector<rerun::Vec2D> sizes;
  std::vector<rerun::components::Text> labels;
  for (const auto &detection : detections) {
    const auto &box = detection.bbox.rect;
    mins.push_back({static_cast<float>(box.x), static_cast<float>(box.y)});
    sizes.push_back(
        {static_cast<float>(box.width), static_cast<float>(box.height)});
    labels.emplace_back(fmt::format("{:.2f}", detection.bbox.confidence));
  }
  return rerun::Boxes2D::from_mins_and_sizes(mins, sizes)
      .with_labels(std::move(labels));
}

rerun::Points2D keypoints(const std::vector<Detection2D> &detections) {
  std::vector<rerun::components::Position2D> points;
  for (const auto &detection : detections)
    for (const auto &keypoint : detection.keypoints)
      if (keypoint.confidence >= keypoint_confidence_threshold)
        points.emplace_back(static_cast<float>(keypoint.x),
                            static_cast<float>(keypoint.y));
  return rerun::Points2D(std::move(points))
      .with_colors({RerunColors::person_keypoint});
}

rerun::Points3D keypoints_3d(const std::vector<geometry::Detection3D> &poses,
                             float radius_m) {
  std::vector<rerun::components::Position3D> points;
  for (const auto &pose : poses)
    for (const auto &keypoint : pose.keypoints)
      if (keypoint.point)
        points.emplace_back(keypoint.point->x, keypoint.point->y,
                            keypoint.point->z);
  return rerun::Points3D(std::move(points))
      .with_radii({radius_m})
      .with_colors({RerunColors::person_keypoint});
}

rerun::LineStrips2D skeletons(const std::vector<Detection2D> &detections) {
  std::vector<rerun::components::LineStrip2D> limbs;
  for (const auto &detection : detections) {
    const auto &keypoints = detection.keypoints;
    // Detection models have no keypoints.
    if (keypoints.size() != static_cast<std::size_t>(coco_keypoints))
      continue;
    for (const auto &[a, b] : coco_skeleton) {
      const auto &p = keypoints[a];
      const auto &q = keypoints[b];
      if (p.confidence < keypoint_confidence_threshold ||
          q.confidence < keypoint_confidence_threshold)
        continue;
      limbs.emplace_back(rerun::Collection<rerun::encodings::Vec2D>{
          {static_cast<float>(p.x), static_cast<float>(p.y)},
          {static_cast<float>(q.x), static_cast<float>(q.y)}});
    }
  }
  return rerun::LineStrips2D(std::move(limbs))
      .with_colors({RerunColors::person_limb});
}

rerun::LineStrips3D
skeletons_3d(const std::vector<geometry::Detection3D> &poses, float radius_m) {
  std::vector<rerun::components::LineStrip3D> limbs;
  for (const auto &pose : poses) {
    const auto &keypoints = pose.keypoints;
    if (keypoints.size() != static_cast<std::size_t>(coco_keypoints))
      continue;
    for (const auto &[a, b] : coco_skeleton) {
      const auto &p = keypoints[a].point;
      const auto &q = keypoints[b].point;
      if (!p || !q)
        continue;
      limbs.emplace_back(rerun::Collection<rerun::encodings::Vec3D>{
          {p->x, p->y, p->z}, {q->x, q->y, q->z}});
    }
  }
  return rerun::LineStrips3D(std::move(limbs))
      .with_radii({radius_m})
      .with_colors({RerunColors::person_limb});
}

} // namespace viewer

namespace {

using Clock = std::chrono::steady_clock;

// Any clock's duration converts implicitly to floating-point milliseconds.
double to_ms(std::chrono::duration<double, std::milli> duration) {
  return duration.count();
}

} // namespace

ViewerSink::ViewerSink(
    std::unique_ptr<rerun_logger::ViewerConnection> connection,
    RerunConfig settings, Warn warn)
    : viewer_(std::move(connection)), settings_(settings),
      warn_(std::move(warn)) {
  using rerun_logger::RerunColors;
  using rerun_logger::series_line;
  // Fixed colors and names, else Rerun picks them from the path.
  viewer_->log_static("health/wait_ms", series_line(RerunColors::wait, "wait"));
  viewer_->log_static("health/detect_ms",
                      series_line(RerunColors::detect, "detect"));
  viewer_->log_static("health/deproject_ms",
                      series_line(RerunColors::deproject, "deproject"));
  viewer_->log_static("health/log_ms", series_line(RerunColors::log, "log"));
  viewer_->log_static("health/age_ms", series_line(RerunColors::age, "age"));
  viewer_->log_static("health/fps", series_line(RerunColors::fps, "fps"));
}

void ViewerSink::calibration(const geometry::Calibration &calibration) {
  // Color is the root frame; depth is placed relative to it.
  viewer_->log_static("color", viewer::pinhole(calibration.intrinsics.color));
  viewer_->log_static("depth",
                      viewer::transform(calibration.extrinsics.depth_to_color),
                      viewer::pinhole(calibration.intrinsics.depth));
}

void ViewerSink::frame(const Frames &frames,
                       const std::vector<Detection2D> &detections,
                       const std::vector<geometry::Detection3D> &poses,
                       const CamNodeTimings &loop_timings) {
  const auto color_frame = frames.get_color_frame();
  const auto depth_frame = frames.get_depth_frame();
  const rs2::frame reference =
      color_frame ? rs2::frame(color_frame) : rs2::frame(depth_frame);
  if (!reference)
    return;

  viewer_->set_time(frame_index_++, viewer::capture_time_ns(reference));
  timings(loop_timings);
  if (color_frame) {
    // Log even when empty, to clear stale boxes.
    viewer_->log("color/detections", viewer::boxes(detections));
    viewer_->log("color/keypoints", viewer::keypoints(detections));
    viewer_->log("color/skeleton", viewer::skeletons(detections));
    viewer_->log("space/keypoints",
                 viewer::keypoints_3d(poses, settings_.keypoint_3d_radius_m));
    viewer_->log("space/skeleton",
                 viewer::skeletons_3d(poses, settings_.limb_3d_radius_m));
  }

  if (viewer_->image_due()) {
    if (color_frame)
      color(color_frame);
    if (depth_frame)
      depth(depth_frame);
  }
}

void ViewerSink::timings(const CamNodeTimings &loop_timings) {
  const auto now = Clock::now();
  viewer_->log("health/wait_ms", rerun::Scalars(to_ms(loop_timings.wait)));
  viewer_->log("health/detect_ms", rerun::Scalars(to_ms(loop_timings.detect)));
  viewer_->log("health/deproject_ms",
               rerun::Scalars(to_ms(loop_timings.deproject)));
  viewer_->log("health/log_ms", rerun::Scalars(to_ms(loop_timings.log)));
  viewer_->log("health/age_ms", rerun::Scalars(to_ms(loop_timings.age)));
  if (last_frame_ != Clock::time_point{})
    viewer_->log("health/fps",
                 rerun::Scalars(1000.0 / to_ms(now - last_frame_)));
  last_frame_ = now;
}

void ViewerSink::color(const rs2::video_frame &frame) {
  const auto model = viewer::color_model(frame.get_profile().format());
  if (!model) {
    warn_once(warned_color_format_, "color format is not RGB8, BGR8, RGBA8 "
                                    "or BGRA8; not logging color images");
    return;
  }
  if (!viewer::is_packed(frame)) {
    warn_once(warned_color_stride_, "padded color image rows are not "
                                    "supported; not logging color images");
    return;
  }
  viewer_->log("color", viewer::color_image(frame, *model));
}

void ViewerSink::depth(const rs2::depth_frame &frame) {
  if (frame.get_profile().format() != RS2_FORMAT_Z16) {
    warn_once(warned_depth_format_,
              "depth format is not Z16; not logging depth images");
    return;
  }
  if (!viewer::is_packed(frame)) {
    warn_once(warned_depth_stride_, "padded depth image rows are not "
                                    "supported; not logging depth images");
    return;
  }
  viewer_->log("depth",
               viewer::depth_image(frame, settings_.depth_color_range_m));
}

void ViewerSink::warn_once(bool &warned, std::string_view message) {
  if (!warned)
    warn_(fmt::format("Rerun: {} {}", viewer_->root(), message));
  warned = true;
}
