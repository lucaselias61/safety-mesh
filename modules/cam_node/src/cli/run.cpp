#include "camera.hpp"
#include "cli.hpp"
#include "engines/engine.hpp"
#include "engines/opencv_dnn_engine.hpp"
#ifdef CAM_NODE_WITH_TENSORRT
#include "engines/tensorrt/tensorrt_engine.hpp"
#endif
#include "logger.hpp"
#include "pipeline.hpp"
#include "preset.hpp"
#include "stream.hpp"
#include "utils.hpp"
#include "worker.hpp"

#include <CLI/CLI.hpp>
#include <comm/telegram.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

// Backend when ENGINE_BACKEND is unset: the one this build has.
#ifdef CAM_NODE_WITH_TENSORRT
constexpr const char *default_backend = "tensorrt";
#else
constexpr const char *default_backend = "opencv_dnn";
#endif

/// The camera with this serial, else the only connected camera.
Camera select_camera(const std::string &serial) {
  if (!serial.empty())
    return require_camera(serial);
  auto cameras = discover_cameras().cameras;
  if (cameras.size() != 1)
    throw std::runtime_error("Found " + std::to_string(cameras.size()) +
                             " cameras. Connect one camera or set "
                             "CAMERA_SERIAL.");
  return std::move(cameras.front());
}

void run() {
  const auto camera_config = camera_config_from_env();
  if (!camera_config.enabled) {
    std::cout << "Camera disabled with CAMERA_ENABLED, exiting\n";
    return;
  }
  const auto engine_config = engine_config_from_env(default_backend);
  const auto telegram_config = telegram_config_from_env();
  // Read before opening the camera, so a bad file fails early.
  auto depth_preset = preset::read(preset::DEPTH_PRESET_PATH);
  const auto camera = select_camera(camera_config.serial);
  std::cout << "Starting camera " << camera.get_serial() << '\n';
  auto profile =
      PipelineProfile::from_streams(camera.get_device(), camera_config.streams);
  profile.add_preset(std::move(depth_preset));
  std::unique_ptr<Engine> engine;
  if (engine_config.backend == "opencv_dnn") {
    engine = std::make_unique<OpenCVDnnEngine>(engine_config);
  } else if (engine_config.backend == "tensorrt") {
#ifdef CAM_NODE_WITH_TENSORRT
    engine = std::make_unique<TensorRTEngine>(engine_config);
#else
    throw std::runtime_error(
        "TensorRT backend requires a build with -DTENSORRT=ON");
#endif
  } else {
    throw std::runtime_error("Unsupported engine backend: " +
                             engine_config.backend);
  }
  std::optional<comm::TelegramSender> telegram;
  if (telegram_config.host.empty())
    std::cout << "MANAGER_HOST not set, no telegram\n";
  else
    telegram.emplace(telegram_config.host, telegram_config.port);
  // Pass the unique_ptr to the worker using std::move. Now engine == nullptr.
  Worker worker(camera, profile, std::move(engine), std::move(telegram),
                Logger::from_env(camera.get_serial()));
  worker.run();
}

} // namespace

void run_cmd(CLI::App &app) {
  // Settings come from env vars, see .env.example.
  app.add_subcommand("run", "Run a connected camera, set up by env vars")
      ->callback(run);
}
