#include "config.hpp"

#include <librealsense2/rs.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

namespace {

/// @return The value of the env var, or "" if unset.
std::string env(const std::string &name) {
  const char *value = std::getenv(name.c_str());
  return value ? value : "";
}

std::string required(const std::string &name) {
  auto value = env(name);
  if (value.empty())
    throw std::runtime_error("Set " + name + ", see .env.example");
  return value;
}

[[noreturn]] void invalid(const std::string &name, const std::string &value,
                          const std::string &expected) {
  throw std::runtime_error(name + " must be " + expected + ", got '" + value +
                           "'");
}

int positive_int(const std::string &name) {
  const auto value = required(name);
  std::size_t used = 0;
  long number = 0;
  try {
    number = std::stol(value, &used);
  } catch (const std::exception &) {
    used = 0;
  }
  if (used != value.size() || number < 1 ||
      number > std::numeric_limits<int>::max())
    invalid(name, value, "a positive integer");
  return static_cast<int>(number);
}

} // namespace

namespace config {

Path dir() {
  const auto value = env("CAM_NODE_CONFIG_DIR");
  return value.empty() ? "./config" : value;
}

Path models_dir() {
  const auto value = env("CAM_NODE_MODELS_DIR");
  return value.empty() ? "./models" : value;
}

} // namespace config

CameraConfig load_camera_config() {
  return {required("CAM_NODE_CAMERA_SERIAL")};
}

namespace {

using nlohmann::json;

/// Throws if object has a key not in allowed.
void reject_unknown(const json &object, const std::string &prefix,
                    std::initializer_list<const char *> allowed) {
  for (const auto &item : object.items()) {
    bool known = false;
    for (const char *key : allowed)
      known = known || item.key() == key;
    if (!known)
      throw std::invalid_argument("unknown field " + prefix + item.key());
  }
}

/// @return object[key]. Throws naming prefix + key if missing.
const json &field(const json &object, const std::string &prefix,
                  const std::string &key) {
  const auto found = object.find(key);
  if (found == object.end())
    throw std::invalid_argument("missing " + prefix + key);
  return *found;
}

int positive_json_int(const json &value, const std::string &name) {
  // Negative numbers are not unsigned, so they fail here too.
  if (!value.is_number_unsigned() || value.get<std::uint64_t>() < 1 ||
      value.get<std::uint64_t>() >
          static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
    throw std::invalid_argument(name + " must be a positive integer");
  return value.get<int>();
}

/// One stream from root[key]: format, width, height, fps.
StreamConfig stream_from_json(const json &root, rs2_stream type,
                              const std::string &key) {
  const auto &object = field(root, "", key);
  if (!object.is_object())
    throw std::invalid_argument(key + " must be an object");
  const auto prefix = key + ".";
  reject_unknown(object, prefix, {"format", "width", "height", "fps"});

  const auto &format = field(object, prefix, "format");
  if (!format.is_string() || format.get<std::string>().empty())
    throw std::invalid_argument(prefix + "format must be a format name");

  // SDK names: "Color", "Depth".
  return {rs2_stream_to_string(type),
          positive_json_int(field(object, prefix, "width"), prefix + "width"),
          positive_json_int(field(object, prefix, "height"), prefix + "height"),
          positive_json_int(field(object, prefix, "fps"), prefix + "fps"),
          format.get<std::string>()};
}

} // namespace

std::vector<StreamConfig> load_stream_configs(const Path &path) {
  try {
    std::ifstream file(path);
    if (!file)
      throw std::runtime_error("cannot open file");
    const auto root = json::parse(file);
    if (!root.is_object())
      throw std::invalid_argument("expected a JSON object");
    reject_unknown(root, "", {"color", "depth"});
    // Always both. 3D poses need depth and color.
    return {stream_from_json(root, RS2_STREAM_COLOR, "color"),
            stream_from_json(root, RS2_STREAM_DEPTH, "depth")};
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid streams file " + path.string() + ": " +
                             error.what());
  }
}

TelegramConfig load_telegram_config() {
  TelegramConfig config{env("MANAGER_HOST"), 0};
  if (config.host.empty())
    return config;
  const int port = positive_int("MANAGER_PORT");
  if (port > 65535)
    invalid("MANAGER_PORT", std::to_string(port), "at most 65535");
  config.port = static_cast<std::uint16_t>(port);
  return config;
}

namespace {

// A number greater than 0 and at most 1.
double json_share(const json &value, const std::string &name) {
  if (!value.is_number() || !(value.get<double>() > 0.0) ||
      value.get<double>() > 1.0)
    throw std::invalid_argument(name + " must be greater than 0 and at most 1");
  return value.get<double>();
}

} // namespace

RerunConfig load_rerun_config(const Path &path) {
  try {
    std::ifstream file(path);
    if (!file)
      throw std::runtime_error("cannot open file");
    const auto root = json::parse(file);
    if (!root.is_object())
      throw std::invalid_argument("expected a JSON object");
    reject_unknown(
        root, "",
        {"keypoint_3d_radius_m", "limb_3d_radius_m", "depth_color_range_m"});
    const auto positive = [&root](const char *key) {
      const auto &value = field(root, "", key);
      if (!value.is_number() || !(value.get<double>() > 0.0))
        throw std::invalid_argument(std::string(key) + " must be positive");
      return value.get<double>();
    };
    return {static_cast<float>(positive("keypoint_3d_radius_m")),
            static_cast<float>(positive("limb_3d_radius_m")),
            positive("depth_color_range_m")};
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid Rerun file " + path.string() + ": " +
                             error.what());
  }
}

EngineConfig load_engine_config(const Path &path) {
  EngineConfig config;
  try {
    std::ifstream file(path);
    if (!file)
      throw std::runtime_error("cannot open file");
    const auto root = json::parse(file);
    if (!root.is_object())
      throw std::invalid_argument("expected a JSON object");
    reject_unknown(root, "",
                   {"model_name", "confidence_threshold", "nms_threshold",
                    "input_size", "precision"});

    const auto &model_name = field(root, "", "model_name");
    if (!model_name.is_string() || model_name.get<std::string>().empty())
      throw std::invalid_argument("model_name must be a file name");

    config = {
        (config::models_dir() / model_name.get<std::string>()).string(),
        json_share(field(root, "", "confidence_threshold"),
                   "confidence_threshold"),
        json_share(field(root, "", "nms_threshold"), "nms_threshold"),
        positive_json_int(field(root, "", "input_size"), "input_size"),
    };
    if (const auto precision = root.find("precision");
        precision != root.end()) {
      if (!precision->is_string())
        throw std::invalid_argument("precision must be fp32, fp16 or int8");
      config.precision = parse_precision(precision->get<std::string>());
    }
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid inference file " + path.string() + ": " +
                             error.what());
  }
  if (!std::ifstream(config.model_path))
    throw std::runtime_error("Model not found: " + config.model_path +
                             ". Check model_name and CAM_NODE_MODELS_DIR.");
  return config;
}

namespace {

/// Every OpenCV predefined ArUco name: DICT_<N>X<N>_<count>.
bool known_dictionary(const std::string &name) {
  static const std::set<std::string> names = [] {
    std::set<std::string> all;
    for (const int bits : {4, 5, 6, 7})
      for (const int count : {50, 100, 250, 1000})
        all.insert("DICT_" + std::to_string(bits) + "X" + std::to_string(bits) +
                   "_" + std::to_string(count));
    return all;
  }();
  return names.count(name) != 0;
}

void validate(const CalibrationThresholds &thresholds) {
  for (const double share : {thresholds.min_corner_share_per_frame,
                             thresholds.min_frame_share_per_corner,
                             thresholds.min_corners_share_to_solve})
    if (!(share > 0 && share <= 1))
      throw std::invalid_argument("shares must be in (0, 1]");
  if (!(thresholds.max_corner_shift_px > 0))
    throw std::invalid_argument("max_corner_shift_px must be positive");
}

} // namespace

void validate_charuco_config(const CharucoConfig &board) {
  if (board.rows < 2 || board.columns < 2)
    throw std::invalid_argument("rows and columns must be at least 2");
  if (!(board.square_size > 0) || !(board.marker_size > 0))
    throw std::invalid_argument("square and marker size must be positive");
  if (board.marker_size >= board.square_size)
    throw std::invalid_argument("marker must be smaller than the square");
  if (!known_dictionary(board.dictionary))
    throw std::invalid_argument("unknown dictionary " + board.dictionary);
}

CharucoConfig load_charuco_config(const Path &path) {
  try {
    std::ifstream file(path);
    if (!file)
      throw std::runtime_error("cannot open file");
    const auto root = json::parse(file);
    CharucoConfig board{root.at("rows").get<int>(),
                        root.at("columns").get<int>(),
                        // The file is in millimeters, the board in meters.
                        root.at("square_size_mm").get<float>() / 1000.0f,
                        root.at("marker_size_mm").get<float>() / 1000.0f,
                        root.at("dictionary").get<std::string>()};
    validate_charuco_config(board);
    // Optional print style for the tools. Checked only, bad value fails here.
    if (root.contains("hollow")) {
      const auto hollow = root.at("hollow").get<double>();
      if (!(hollow > 0 && hollow < 0.5))
        throw std::invalid_argument("hollow must be in (0, 0.5)");
    }
    return board;
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid board file " + path.string() + ": " +
                             error.what());
  }
}

CalibrationThresholds load_calibration_thresholds(const Path &path) {
  try {
    std::ifstream file(path);
    if (!file)
      throw std::runtime_error("cannot open file");
    const auto root = json::parse(file);
    if (!root.is_object())
      throw std::invalid_argument("expected a JSON object");
    CalibrationThresholds thresholds;
    const std::map<std::string, double *> fields = {
        {"min_corner_share_per_frame", &thresholds.min_corner_share_per_frame},
        {"min_frame_share_per_corner", &thresholds.min_frame_share_per_corner},
        {"min_corners_share_to_solve", &thresholds.min_corners_share_to_solve},
        {"max_corner_shift_px", &thresholds.max_corner_shift_px},
    };
    for (const auto &item : root.items()) {
      const auto found = fields.find(item.key());
      // Unknown keys are usually typos, which would silently keep a default.
      if (found == fields.end())
        throw std::invalid_argument("unknown field " + item.key());
      *found->second = item.value().get<double>();
    }
    validate(thresholds);
    return thresholds;
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid thresholds file " + path.string() + ": " +
                             error.what());
  }
}
