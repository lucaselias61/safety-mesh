#include "camera.hpp"
#include "cli.hpp"
#include "pipeline.hpp"
#include "shutdown.hpp"
#include "utils.hpp"
#include "world_pose.hpp"

#include <CLI/CLI.hpp>
#include <fmt/format.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct Options {
  std::string serial;
  std::string board;
  std::string thresholds; // Empty: defaults.
  int frames = 30;
  int timeout_s = 30;
  std::string out; // Empty: print only.
};

/// @brief Wraps the color frame's pixels. No copy: use before the frame ends.
/// @throws std::runtime_error for formats other than RGB8 and BGR8.
cv::Mat color_image(const rs2::video_frame &frame) {
  const auto format = frame.get_profile().format();
  if (format != RS2_FORMAT_RGB8 && format != RS2_FORMAT_BGR8)
    throw std::runtime_error(std::string("Color format ") +
                             rs2_format_to_string(format) +
                             " is not supported, use RGB8 or BGR8");
  return cv::Mat(frame.get_height(), frame.get_width(), CV_8UC3,
                 const_cast<void *>(frame.get_data()),
                 static_cast<std::size_t>(frame.get_stride_in_bytes()));
}

/// @brief Color stream at the camera's highest resolution, at the lowest fps.
/// Lowest fps allows the longest exposure, so less gain and noise in dim light.
/// @throws std::runtime_error if the camera has no color stream in these
/// formats.
StreamConfig highest_resolution_color(const Camera &camera) {
  auto profiles =
      filter_stream_profiles(camera.get_supported_stream_profiles(), "color");
  profiles.erase(std::remove_if(profiles.begin(), profiles.end(),
                                [](const StreamProfile &profile) {
                                  return profile.format() != RS2_FORMAT_RGB8 &&
                                         profile.format() != RS2_FORMAT_BGR8;
                                }),
                 profiles.end());
  if (profiles.empty())
    throw std::runtime_error("Camera has no color stream in RGB8 or BGR8");

  // Stable sorts: by resolution, then by fps.
  profiles = sort_stream_profiles_by_key(profiles, "fps");
  profiles = sort_stream_profiles_by_key(profiles, "resolution");
  // Highest resolution at highest fps is last.
  const auto &highest = profiles.back();
  // The first matching profile has the lowest fps.
  const auto &best = *std::find_if(
      profiles.begin(), profiles.end(), [&highest](const StreamProfile &p) {
        return p.width() == highest.width() && p.height() == highest.height();
      });
  return {rs2_stream_to_string(best.stream_type()), best.width(), best.height(),
          best.fps(), rs2_format_to_string(best.format())};
}

/// @brief Feeds color frames to the estimator until enough are used, then
/// solves the pose.
/// @details Streams only color, at the lowest fps for the highest resolution
/// @throws std::runtime_error if the camera or a color stream is missing, the
/// time runs out, shutdown is requested, the camera or board moves or the
/// estimate fails.
world_pose::Result calibrate(const Options &options) {
  const auto board = world_pose::load_board(options.board);
  const auto thresholds = options.thresholds.empty()
                              ? world_pose::Thresholds{}
                              : world_pose::load_thresholds(options.thresholds);
  const auto camera = require_camera(options.serial);
  const auto color_config = highest_resolution_color(camera);
  Pipeline pipeline(camera, PipelineProfile::from_streams(camera.get_device(),
                                                          {color_config}));
  pipeline.start();

  // Built from the first color frame, which carries the active intrinsics.
  std::optional<world_pose::Estimator> estimator;
  int skipped = 0;
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::seconds(options.timeout_s);
  try {
    while (!estimator || estimator->frames() < options.frames) {
      if (shutdown_requested)
        throw std::runtime_error("Calibration interrupted");
      if (std::chrono::steady_clock::now() > deadline)
        throw std::runtime_error(fmt::format(
            "Board seen in {} of {} frames within {} s. Check that the "
            "whole board is visible and matches the board file",
            estimator ? estimator->frames() : 0, options.frames,
            options.timeout_s));
      const auto frames = pipeline.get_frames();
      if (!frames)
        continue;
      const auto color = frames.get_color_frame();
      if (!color)
        continue;
      if (!estimator) {
        const auto intr = color.get_profile()
                              .as<rs2::video_stream_profile>()
                              .get_intrinsics();
        // fx and fy in pixels, to size the board for the camera distance.
        fmt::print("Color intrinsics {}x{}: fx {:.1f}, fy {:.1f}, ppx {:.1f}, "
                   "ppy {:.1f}\n",
                   intr.width, intr.height, intr.fx, intr.fy, intr.ppx,
                   intr.ppy);
        estimator.emplace(board, intr, thresholds);
      }
      if (!estimator->add(color_image(color)))
        ++skipped;
      // \033[K clears what is left of a longer earlier line.
      fmt::print("\r\033[KFrames used {}/{}, skipped {}, corners {}/{}",
                 estimator->frames(), options.frames, skipped,
                 estimator->last_corners(), estimator->board_corners());
      std::fflush(stdout);
    }
  } catch (...) {
    fmt::print("\n");
    pipeline.stop();
    throw;
  }
  fmt::print("\n");
  pipeline.stop();
  return estimator->solve(camera.get_serial());
}

void print_result(const world_pose::Result &result) {
  const auto &m = result.camera_to_world;
  const std::time_t time =
      std::chrono::system_clock::to_time_t(result.timestamp);
  char when[32];
  std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&time));

  fmt::print("Camera {} pose in the board frame\n", result.serial);
  fmt::print("  estimated at   {}\n", when);
  fmt::print("  frames used    {}\n", result.frames);
  fmt::print("  corners used   {}\n", result.corners);
  fmt::print("  reprojection   {:.3f} px\n", result.reprojection_error);
  fmt::print("  position (m)   x {:.4f}  y {:.4f}  z {:.4f}\n", m(0, 3),
             m(1, 3), m(2, 3));
  fmt::print("  camera_to_world (meters)\n");
  for (int row = 0; row < 4; ++row)
    fmt::print("    [{:9.5f} {:9.5f} {:9.5f} {:9.5f}]\n", m(row, 0), m(row, 1),
               m(row, 2), m(row, 3));
}

} // namespace

void calibrate_cmd(CLI::App &app) {
  // The callback owns these objects beyond command registration.
  auto options = std::make_shared<Options>();
  auto *command = app.add_subcommand(
      "calibrate", "Find the camera's pose from the ChArUco board in view");
  command
      ->add_option("--serial", options->serial, "Serial number of the camera")
      ->required()
      ->check([](const std::string &value) {
        return value.empty() ? "Serial number cannot be empty" : "";
      });
  command
      ->add_option("--board", options->board, "Path to the ChArUco board file")
      ->required()
      ->check(CLI::ExistingFile);
  command
      ->add_option("--thresholds", options->thresholds,
                   "Path to the thresholds file. Default: built-in values")
      ->check(CLI::ExistingFile);
  command
      ->add_option("--frames", options->frames,
                   "Frames with the board to average")
      ->capture_default_str()
      ->check(CLI::PositiveNumber);
  command
      ->add_option("--timeout", options->timeout_s,
                   "Seconds to wait for enough frames")
      ->capture_default_str()
      ->check(CLI::PositiveNumber);
  command->add_option("--out", options->out,
                      "Also write the result as JSON to this file");

  command->callback([options] {
    const auto result = calibrate(*options);
    print_result(result);
    if (options->out.empty())
      return;
    world_pose::save_result(result, options->out);
    fmt::print("Saved to {}\n", options->out);
  });
}
