// Inference file loading. No camera, no model run.

#include "config.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

const Path dir = std::filesystem::temp_directory_path();
const Path path = dir / "inference_config_test.json";
// Stands in for the model in MODELS_PATH. Only its existence is checked.
const Path model = dir / "inference_config_test.onnx";

std::string with_model(const std::string &rest) {
  return R"({"model_name": "inference_config_test.onnx")" + rest + "}";
}

EngineConfig load(const std::string &json) {
  std::ofstream(path) << json;
  return load_engine_config(path);
}

bool rejects(const std::string &json) {
  try {
    load(json);
  } catch (const std::runtime_error &) {
    return true;
  }
  return false;
}

const char *const valid_rest = R"(, "confidence_threshold": 0.25,
  "nms_threshold": 0.45, "input_size": 640)";

void test_valid() {
  const auto config =
      load(with_model(std::string(valid_rest) + R"(, "precision": "fp16")"));
  CHECK(config.model_path == model.string());
  CHECK(config.confidence_threshold == 0.25);
  CHECK(config.nms_threshold == 0.45);
  CHECK(config.input_size == 640);
  CHECK(config.precision == Precision::fp16);
}

void test_precision_default() {
  CHECK(load(with_model(valid_rest)).precision == Precision::fp32);
}

void test_dirs_from_env() {
  unsetenv("CONFIG_PATH");
  CHECK(config::dir() == "./config");
  CHECK(config::inference() == "./config/inference.json");
  setenv("CONFIG_PATH", "/etc/cam_node", 1);
  CHECK(config::dir() == "/etc/cam_node");
  // Empty counts as unset.
  setenv("CONFIG_PATH", "", 1);
  CHECK(config::dir() == "./config");
  unsetenv("CONFIG_PATH");

  unsetenv("MODELS_PATH");
  CHECK(config::models_dir() == "./models");
  setenv("MODELS_PATH", dir.c_str(), 1);
  CHECK(config::models_dir() == dir);
}

// The repo's inference file. Its model is not in MODELS_PATH, so only the
// model check may fail.
void test_shipped_file() {
  try {
    load_engine_config(std::string(CAM_NODE_CONFIG_DIR) + "/inference.json");
  } catch (const std::runtime_error &error) {
    CHECK(std::string(error.what()).rfind("Model not found", 0) == 0);
  }
}

void test_invalid() {
  const std::string invalid[] = {
      "",
      "[]",
      // Missing fields.
      with_model(R"(, "confidence_threshold": 0.25, "nms_threshold": 0.45)"),
      R"({"confidence_threshold": 0.25, "nms_threshold": 0.45, "input_size": 640})",
      // Unknown fields. model_path is the old name.
      with_model(std::string(valid_rest) + R"(, "input_szie": 640)"),
      with_model(std::string(valid_rest) + R"(, "model_path": "/m.onnx")"),
      // Out of range or wrongly typed.
      with_model(
          R"(, "confidence_threshold": 0, "nms_threshold": 0.45, "input_size": 640)"),
      with_model(
          R"(, "confidence_threshold": 1.5, "nms_threshold": 0.45, "input_size": 640)"),
      with_model(
          R"(, "confidence_threshold": "0.25", "nms_threshold": 0.45, "input_size": 640)"),
      with_model(
          R"(, "confidence_threshold": 0.25, "nms_threshold": 0.45, "input_size": 0)"),
      with_model(
          R"(, "confidence_threshold": 0.25, "nms_threshold": 0.45, "input_size": 640.5)"),
      with_model(std::string(valid_rest) + R"(, "precision": "fp64")"),
      with_model(std::string(valid_rest) + R"(, "precision": 32)"),
      // Model name empty or not a string.
      R"({"model_name": "", "confidence_threshold": 0.25,
          "nms_threshold": 0.45, "input_size": 640})",
      R"({"model_name": 1, "confidence_threshold": 0.25,
          "nms_threshold": 0.45, "input_size": 640})",
      // Model not in MODELS_PATH.
      R"({"model_name": "missing.onnx", "confidence_threshold": 0.25,
          "nms_threshold": 0.45, "input_size": 640})",
  };
  for (const auto &json : invalid)
    CHECK(rejects(json));
}

void test_missing_file() {
  bool threw = false;
  try {
    load_engine_config("/nonexistent/inference.json");
  } catch (const std::runtime_error &) {
    threw = true;
  }
  CHECK(threw);
}

} // namespace

int main() {
  std::ofstream(model) << "model";
  test_dirs_from_env(); // Leaves MODELS_PATH at dir.
  test_valid();
  test_precision_default();
  test_shipped_file();
  test_invalid();
  test_missing_file();
  std::filesystem::remove(path);
  std::filesystem::remove(model);
  if (failures > 0) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("inference config tests passed\n");
  return 0;
}
