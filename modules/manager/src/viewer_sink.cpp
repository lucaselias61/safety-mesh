#include "viewer_sink.hpp"

#include <colors.hpp>

#include <fmt/format.h>

#include <array>
#include <chrono>
#include <string>
#include <utility>

namespace viewer {

rerun::Transform3D transform(const Transform &child_to_parent) {
  // Rerun takes the rotation column-major. Transform is rows.
  std::array<float, 9> rotation{};
  for (std::size_t row = 0; row < 3; ++row)
    for (std::size_t column = 0; column < 3; ++column)
      rotation[column * 3 + row] =
          static_cast<float>(child_to_parent[row][column]);
  const std::array<float, 3> translation{
      static_cast<float>(child_to_parent[0][3]),
      static_cast<float>(child_to_parent[1][3]),
      static_cast<float>(child_to_parent[2][3])};
  return rerun::Transform3D::from_translation_mat3x3(
      rerun::components::Translation3D(translation.data()),
      rerun::components::TransformMat3x3(rotation));
}

} // namespace viewer

namespace {

using rerun_logger::RerunColors;

rerun::components::Position3D position(const Point3 &point) {
  return {static_cast<float>(point[0]), static_cast<float>(point[1]),
          static_cast<float>(point[2])};
}

} // namespace

ViewerSink::ViewerSink(
    std::unique_ptr<rerun_logger::ViewerConnection> connection,
    RerunConfig sizes)
    : viewer_(std::move(connection)), sizes_(sizes) {}

void ViewerSink::cameras(const std::vector<CameraConfig> &cameras) {
  for (const auto &camera : cameras)
    viewer_->log_static("cams/" + camera.serial,
                        viewer::transform(camera.camera_to_world));
}

void ViewerSink::robots(const std::vector<RobotConfig> &robots) {
  using rerun_logger::series_line;
  for (const auto &robot : robots) {
    // Names carry the id, since one plot shows every robot.
    const std::string health = "robots/" + robot.id + "/health/";
    const std::string &id = robot.id;
    viewer_->log_static(health + "idle_ms",
                        series_line(RerunColors::wait, id + " idle"));
    viewer_->log_static(health + "read_ms",
                        series_line(RerunColors::read, id + " read"));
    viewer_->log_static(health + "log_ms",
                        series_line(RerunColors::log, id + " log"));
    viewer_->log_static(health + "period_ms",
                        series_line(RerunColors::period, id + " period"));
    viewer_->log_static(health + "people_age_ms",
                        series_line(RerunColors::age, id + " people_age"));
  }
}

void ViewerSink::robot(const WorldRobot &state) {
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  viewer_->set_time(
      frame_index_++,
      std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());

  const std::string root = "robots/" + state.id;
  viewer_->log(root + "/tcp", rerun::Points3D({position(state.tcp)})
                                  .with_radii({sizes_.tcp_radius_m})
                                  .with_colors({RerunColors::robot_tcp}));
  if (!state.joints)
    return;
  std::vector<rerun::components::Position3D> joints;
  std::vector<rerun::encodings::Vec3D> chain;
  for (const auto &joint : *state.joints) {
    joints.push_back(position(joint));
    chain.emplace_back(static_cast<float>(joint[0]),
                       static_cast<float>(joint[1]),
                       static_cast<float>(joint[2]));
  }
  viewer_->log(root + "/joints", rerun::Points3D(std::move(joints))
                                     .with_radii({sizes_.joint_radius_m})
                                     .with_colors({RerunColors::robot_joint}));
  viewer_->log(
      root + "/links",
      rerun::LineStrips3D(rerun::components::LineStrip3D(std::move(chain)))
          .with_radii({sizes_.link_radius_m})
          .with_colors({RerunColors::robot_link}));
}

void ViewerSink::closest_points(const std::string &robot_id,
                                const std::optional<ClosestPoints> &closest) {
  // Same time as the robot just logged by this thread.
  const std::string path = "robots/" + robot_id + "/closest_points";
  if (!closest) {
    viewer_->log(path, rerun::Clear::FLAT);
    return;
  }
  const auto vec = [](const Point3 &point) {
    return rerun::encodings::Vec3D(static_cast<float>(point[0]),
                                   static_cast<float>(point[1]),
                                   static_cast<float>(point[2]));
  };
  viewer_->log(
      path,
      rerun::LineStrips3D(rerun::components::LineStrip3D(
                              {vec(closest->robot), vec(closest->person)}))
          .with_radii({sizes_.closest_radius_m})
          .with_colors({RerunColors::closest_points})
          .with_labels({fmt::format("{:.2f} m", closest->meters)}));
}

void ViewerSink::timings(const std::string &robot_id,
                         const GuardTimings &timings) {
  const std::string root = "robots/" + robot_id + "/health/";
  // Same time as the robot just logged by this thread.
  const auto ms = [](auto duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
  };
  viewer_->log(root + "idle_ms", rerun::Scalars(ms(timings.idle)));
  viewer_->log(root + "read_ms", rerun::Scalars(ms(timings.read)));
  viewer_->log(root + "log_ms", rerun::Scalars(ms(timings.log)));
  if (timings.period)
    viewer_->log(root + "period_ms", rerun::Scalars(ms(*timings.period)));
  if (timings.people_age)
    viewer_->log(root + "people_age_ms",
                 rerun::Scalars(ms(*timings.people_age)));
}
