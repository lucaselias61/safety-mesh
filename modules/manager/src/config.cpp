#include "config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {

namespace fs = std::filesystem;

/// @throws std::runtime_error if text is not YYYY-MM-DDTHH:MM:SSZ.
std::chrono::system_clock::time_point parse_utc(const std::string &text) {
  std::tm utc{};
  std::istringstream in(text);
  in >> std::get_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
  if (in.fail())
    throw std::runtime_error("estimated_at is not UTC ISO 8601: " + text);
  return std::chrono::system_clock::from_time_t(timegm(&utc));
}

/// @return std::nullopt if any DH value is null.
std::optional<std::vector<DhJoint>> parse_dh(const nlohmann::json &joints) {
  std::vector<DhJoint> dh;
  for (const auto &joint : joints) {
    for (const char *key : {"a_m", "alpha_deg", "d_m", "theta_offset_deg"})
      if (joint.at(key).is_null())
        return std::nullopt;
    dh.push_back(
        {joint.at("name").get<std::string>(), joint.at("a_m").get<double>(),
         joint.at("alpha_deg").get<double>(), joint.at("d_m").get<double>(),
         joint.at("theta_offset_deg").get<double>()});
  }
  return dh;
}

RobotConfig load_robot(const fs::path &path) {
  try {
    const auto json = load_json(path);
    const auto &plc = json.at("plc");
    return {json.at("id").get<std::string>(),
            {json.at("model").get<std::string>(), parse_dh(json.at("joints"))},
            {plc.at("ip").get<std::string>(),
             plc.at("net_id").get<std::string>(),
             plc.at("port").get<std::uint16_t>(),
             plc.at("symbol").get<std::string>()},
            parse_transform(json.at("base_to_world"), "base_to_world")};
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid robot file " + path.string() + ": " +
                             error.what());
  }
}

/// The .json files of a folder, sorted. None if the folder is missing.
std::vector<fs::path> json_files(const fs::path &folder) {
  std::vector<fs::path> files;
  if (fs::is_directory(folder))
    for (const auto &entry : fs::directory_iterator(folder))
      if (entry.path().extension() == ".json")
        files.push_back(entry.path());
  std::sort(files.begin(), files.end());
  return files;
}

} // namespace

nlohmann::json load_json(const std::filesystem::path &path) {
  std::ifstream file(path);
  if (!file)
    throw std::runtime_error("cannot open " + path.string());
  return nlohmann::json::parse(file);
}

std::vector<std::string> camera_serials() {
  const char *value = std::getenv("CAMERA_SERIALS");
  std::istringstream list(value ? value : "");
  std::vector<std::string> serials;
  for (std::string serial; std::getline(list, serial, ',');)
    if (!serial.empty())
      serials.push_back(serial);
  if (serials.empty())
    throw std::runtime_error("Set CAMERA_SERIALS, see .env.example");
  return serials;
}

std::string manager_ams_net_id() {
  const char *value = std::getenv("MANAGER_AMS_NET_ID");
  if (!value || !*value)
    throw std::runtime_error("Set MANAGER_AMS_NET_ID, see .env.example");
  return value;
}

Transform parse_transform(const nlohmann::json &rows, const std::string &name) {
  if (!rows.is_array() || rows.size() != 4)
    throw std::runtime_error(name + " must have 4 rows");
  Transform transform{};
  for (std::size_t row = 0; row < 4; ++row) {
    const auto &values = rows[row];
    if (!values.is_array() || values.size() != 4)
      throw std::runtime_error(name + " rows must have 4 values");
    for (std::size_t column = 0; column < 4; ++column)
      transform[row][column] = values[column].get<double>();
  }
  validate_transform(transform, name);
  return transform;
}

CameraConfig load_camera_config(const std::filesystem::path &path,
                                const std::string &expected_serial) {
  try {
    const auto json = load_json(path);
    CameraConfig camera{
        json.at("serial").get<std::string>(),
        parse_transform(json.at("camera_to_world"), "camera_to_world"),
        json.at("reprojection_error_px").get<double>(),
        parse_utc(json.at("estimated_at").get<std::string>())};
    if (camera.serial != expected_serial)
      throw std::runtime_error("serial " + camera.serial + " does not match " +
                               expected_serial);
    return camera;
  } catch (const std::exception &error) {
    throw std::runtime_error("Invalid camera pose file " + path.string() +
                             ": " + error.what());
  }
}

ManagerConfig load_manager_config(const fs::path &directory,
                                  const std::vector<std::string> &serials) {
  ManagerConfig config;
  for (const auto &serial : serials)
    config.cameras.push_back(
        load_camera_config(directory / "cameras" / (serial + ".json"), serial));

  std::set<std::string> ids;
  for (const auto &path : json_files(directory / "robots")) {
    auto robot = load_robot(path);
    if (!ids.insert(robot.id).second)
      throw std::runtime_error("Robot id " + robot.id + " in " + path.string() +
                               " is used twice");
    config.robots.push_back(std::move(robot));
  }
  return config;
}

std::uint16_t manager_port() {
  const char *value = std::getenv("MANAGER_PORT");
  const std::string text = value ? value : "";
  if (text.empty())
    throw std::runtime_error("Set MANAGER_PORT, see .env.example");
  const bool digits =
      text.size() <= 5 && std::all_of(text.begin(), text.end(), [](char c) {
        return std::isdigit(static_cast<unsigned char>(c));
      });
  const int port = digits ? std::stoi(text) : 0;
  if (port < 1 || port > 65535)
    throw std::runtime_error("MANAGER_PORT must be a port from 1 to 65535, "
                             "got '" +
                             text + "'");
  return static_cast<std::uint16_t>(port);
}
