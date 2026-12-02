#pragma once

#include "camera.hpp"
#include "engines/engine.hpp"
#include "frames.hpp"
#include "geometry.hpp"
#include "logger.hpp"
#include "pipeline.hpp"

#include <comm/telegram.hpp>

#include <memory>
#include <optional>
#include <vector>

class Worker {
public:
  /// @param telegram Sender to the manager. Empty sends nothing.
  /// @param logger Text and viewer output.
  explicit Worker(const Camera &cam, const PipelineProfile &profile,
                  std::unique_ptr<Engine> engine,
                  std::optional<comm::TelegramSender> telegram,
                  Logger logger = Logger())
      : cam_(cam), pipeline_(cam, profile), engine_(std::move(engine)),
        telegram_(std::move(telegram)), logger_(std::move(logger)) {}

  void run();
  void stop();
  bool is_running() const;

private:
  Camera cam_;
  bool running_ = false;
  Pipeline pipeline_;
  std::unique_ptr<Engine> engine_;
  std::optional<comm::TelegramSender> telegram_;
  // Last send result. Logs only when it changes, not every frame.
  comm::SendResult last_send_ = comm::SendResult::sent;
  Logger logger_;

  void submit(const Frames &frames,
              const std::vector<geometry::Detection3D> &poses);
};
