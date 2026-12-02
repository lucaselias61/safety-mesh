// Preset parsing. No camera.

#include "preset.hpp"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <stdexcept>
#include <string>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

bool parse_throws(const std::string &text) {
  try {
    preset::parse(text);
  } catch (const std::runtime_error &) {
    return true;
  }
  return false;
}

void test_comments() {
  const auto json = nlohmann::json::parse(preset::parse(R"({
    // Census window
    "param-censususize": 9, /* max */
    "param-censusvsize": 9
  })"));
  CHECK(json.at("param-censususize") == 9);
  CHECK(json.at("param-censusvsize") == 9);
}

void test_invalid() {
  CHECK(parse_throws(""));
  CHECK(parse_throws("{\"param-censususize\": }"));
  CHECK(parse_throws("[1, 2]"));
}

// The repo's preset file.
void test_shipped_preset() {
  const auto path = std::string(CAM_NODE_CONFIG_DIR) +
                    "/presets/depth_high_accuracy_preset.json";
  const auto json = nlohmann::json::parse(preset::read(path));
  CHECK(json.at("parameters").at("param-censususize") == 9);
}

void test_missing_file() {
  bool threw = false;
  try {
    preset::read("/nonexistent/preset.json");
  } catch (const std::runtime_error &) {
    threw = true;
  }
  CHECK(threw);
}

} // namespace

int main() {
  test_comments();
  test_invalid();
  test_shipped_preset();
  test_missing_file();
  if (failures > 0) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("preset tests passed\n");
  return 0;
}
