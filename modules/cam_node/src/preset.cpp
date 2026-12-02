#include "preset.hpp"

#include <librealsense2/rs_advanced_mode.hpp>
#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace preset {

std::string parse(const std::string &text) {
  nlohmann::json json;
  try {
    json = nlohmann::json::parse(text, nullptr, true, /*ignore_comments=*/true);
  } catch (const nlohmann::json::parse_error &error) {
    throw std::runtime_error(std::string("is not valid JSON: ") + error.what());
  }
  if (!json.is_object())
    throw std::runtime_error("is not a JSON object");
  return json.dump();
}

std::string read(const std::filesystem::path &path) {
  std::ifstream file(path);
  if (!file)
    throw std::runtime_error("Preset not found: " + path.string());
  std::stringstream text;
  text << file.rdbuf();
  try {
    return parse(text.str());
  } catch (const std::runtime_error &error) {
    throw std::runtime_error("Preset " + path.string() + " " + error.what());
  }
}

void apply(const rs2::device &device, const std::string &json) {
  rs400::advanced_mode advanced(device);
  if (!advanced.is_enabled()) {
    // Saved in the camera, so only needed once.
    advanced.toggle_advanced_mode(true);
    throw std::runtime_error("Advanced mode was off. Turned it on, camera is "
                             "restarting. Run again.");
  }
  advanced.load_json(json);
}

} // namespace preset
