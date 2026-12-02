// Streams file loading. No camera.

#include "config.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

const Path path = std::filesystem::temp_directory_path() / "streams_test.json";

const char *const valid = R"({
  "color": {"format": "BGR8", "width": 1280, "height": 720, "fps": 30},
  "depth": {"format": "Z16", "width": 848, "height": 480, "fps": 30}
})";

std::vector<StreamConfig> load(const std::string &json) {
  std::ofstream(path) << json;
  return load_stream_configs(path);
}

bool rejects(const std::string &json) {
  try {
    load(json);
  } catch (const std::runtime_error &) {
    return true;
  }
  return false;
}

void test_valid() {
  const auto streams = load(valid);
  CHECK(streams.size() == 2);
  CHECK(streams[0].name == "Color");
  CHECK(streams[0].format == "BGR8");
  CHECK(streams[0].width == 1280);
  CHECK(streams[0].height == 720);
  CHECK(streams[0].fps == 30);
  CHECK(streams[1].name == "Depth");
  CHECK(streams[1].format == "Z16");
  CHECK(streams[1].width == 848);
}

// The repo's streams file.
void test_shipped_file() {
  const auto streams =
      load_stream_configs(std::string(CAM_NODE_CONFIG_DIR) + "/streams.json");
  CHECK(streams.size() == 2);
  CHECK(streams[0].name == "Color");
  CHECK(streams[1].name == "Depth");
}

void test_invalid() {
  const char *const invalid[] = {
      "",
      "[]",
      R"({"color": {"format": "RGB8", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": 1, "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      // Unknown fields.
      R"({"color": {"format": "RGB8", "width": 640, "height": 480, "fps": 15},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15},
          "infrared": {}})",
      R"({"color": {"format": "RGB8", "width": 640, "height": 480, "fps": 15,
                    "witdh": 640},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      // Missing, empty or wrongly typed values.
      R"({"color": {"format": "RGB8", "width": 640, "height": 480},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": {"format": "", "width": 640, "height": 480, "fps": 15},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": {"format": "RGB8", "width": "640", "height": 480, "fps": 15},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": {"format": "RGB8", "width": 640.5, "height": 480, "fps": 15},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": {"format": "RGB8", "width": 640, "height": 480, "fps": 0},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": {"format": "RGB8", "width": 640, "height": -480, "fps": 15},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
      R"({"color": {"format": "RGB8", "width": 4294967296, "height": 480, "fps": 15},
          "depth": {"format": "Z16", "width": 640, "height": 480, "fps": 15}})",
  };
  for (const char *json : invalid)
    CHECK(rejects(json));
}

void test_missing_file() {
  bool threw = false;
  try {
    load_stream_configs("/nonexistent/streams.json");
  } catch (const std::runtime_error &) {
    threw = true;
  }
  CHECK(threw);
}

} // namespace

int main() {
  test_valid();
  test_shipped_file();
  test_invalid();
  test_missing_file();
  std::filesystem::remove(path);
  if (failures > 0) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("streams tests passed\n");
  return 0;
}
