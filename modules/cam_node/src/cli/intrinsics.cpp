#include "camera.hpp"
#include "cli.hpp"
#include "stream.hpp"
#include "utils.hpp"

#include <CLI/CLI.hpp>
#include <fmt/format.h>
#include <librealsense2/rs.hpp>
#include <nlohmann/json.hpp>

#include <iostream>
#include <memory>
#include <string>

namespace {

// The SDK stores floats. Shortest float text as a double, so the JSON shows
// 643.1234 and not 643.1234130859375.
double json_number(float value) { return std::stod(fmt::format("{}", value)); }

// Returns the intrinsics of the color stream calibrate uses, as JSON.
// - ppx and ppy count from the center of the top left pixel, like OpenCV.
// - coeffs in SDK order. calibrate hands them to OpenCV as k1 k2 p1 p2 k3.
nlohmann::ordered_json color_intrinsics(const std::string &serial) {
  const auto camera = require_camera(serial);
  const auto config =
      highest_resolution_color(camera.get_supported_stream_profiles());
  const auto intrinsics =
      StreamProfile(camera.get_device(), config).intrinsics();
  auto coeffs = nlohmann::ordered_json::array();
  for (const float coeff : intrinsics.coeffs)
    coeffs.push_back(json_number(coeff));
  return {
      {"serial", camera.get_serial()},
      {"name", camera.get_name()},
      {"stream", config.name},
      {"format", config.format},
      {"fps", config.fps},
      {"width", intrinsics.width},
      {"height", intrinsics.height},
      {"fx", json_number(intrinsics.fx)},
      {"fy", json_number(intrinsics.fy)},
      {"ppx", json_number(intrinsics.ppx)},
      {"ppy", json_number(intrinsics.ppy)},
      {"model", rs2_distortion_to_string(intrinsics.model)},
      {"coeffs", coeffs},
  };
}

} // namespace

void intrinsics_cmd(CLI::App &app) {
  // The callback owns this beyond command registration.
  auto serial = std::make_shared<std::string>();
  auto *command = app.add_subcommand(
      "intrinsics",
      "Print the color intrinsics and distortion calibrate uses, as JSON");
  command->add_option("--serial", *serial, "Serial number of the camera")
      ->required()
      ->check([](const std::string &value) {
        return value.empty() ? "Serial number cannot be empty" : "";
      });
  command->callback(
      [serial] { std::cout << color_intrinsics(*serial).dump(2) << '\n'; });
}
