#include "viewer_connection.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace rerun_logger {

namespace {

/// @return The value of the environment variable, or "" if unset.
std::string env(const char *name) {
  const char *value = std::getenv(name);
  return value ? value : "";
}

/// @return RERUN_PORT, or 9876 if unset.
/// @throws std::invalid_argument if it is not a port from 1 to 65535.
int port_from_env() {
  const std::string text = env("RERUN_PORT");
  if (text.empty())
    return 9876;
  const bool digits =
      text.size() <= 5 && std::all_of(text.begin(), text.end(), [](char c) {
        return std::isdigit(static_cast<unsigned char>(c));
      });
  const int port = digits ? std::stoi(text) : 0;
  if (port < 1 || port > 65535)
    throw std::invalid_argument(
        "RERUN_PORT must be a port from 1 to 65535, got '" + text + "'");
  return port;
}

} // namespace

std::optional<ViewerSettings> settings_from_env() {
  const std::string host = env("RERUN_HOST");
  if (host.empty())
    return std::nullopt;
  // Catches a URL or host:port, e.g. rerun+http://rerun:9876/proxy.
  if (host.find_first_of(":/") != std::string::npos)
    throw std::invalid_argument("RERUN_HOST must be a host name or IP, "
                                "without scheme or port, got '" +
                                host + "'");
  ViewerSettings settings;
  settings.url =
      "rerun+http://" + host + ":" + std::to_string(port_from_env()) + "/proxy";
  return settings;
}

ViewerConnection::ViewerConnection(std::string root, std::string url,
                                   double image_fps)
    // One recording shared by all nodes: one timeline.
    : rec_("safety_mesh", "safety_mesh"), root_(std::move(root)),
      url_(std::move(url)), images_enabled_(image_fps > 0.0),
      image_period_(images_enabled_
                        ? std::chrono::duration_cast<Clock::duration>(
                              std::chrono::duration<double>(1.0 / image_fps))
                        : Clock::duration::zero()) {}

std::unique_ptr<ViewerConnection>
ViewerConnection::connect(const ViewerSettings &settings, std::string root) {
  // Private constructor, so no std::make_unique.
  std::unique_ptr<ViewerConnection> connection(
      new ViewerConnection(std::move(root), settings.url, settings.image_fps));
  const auto error = connection->rec_.connect_grpc(settings.url);
  if (error.is_err())
    throw std::invalid_argument("cannot use Rerun at '" + settings.url +
                                "': " + error.description);
  return connection;
}

std::string ViewerConnection::path(std::string_view child) const {
  if (child.empty())
    return root_;
  std::string result = root_;
  result += '/';
  result += child;
  return result;
}

void ViewerConnection::set_time(std::int64_t frame,
                                std::int64_t capture_time_ns) {
  rec_.set_time_sequence("frame", frame);
  rec_.set_time_timestamp_nanos_since_epoch("capture_time", capture_time_ns);
}

bool ViewerConnection::image_due() {
  if (!images_enabled_)
    return false;
  const auto now = Clock::now();
  if (now - last_image_ < image_period_)
    return false;
  last_image_ = now;
  return true;
}

} // namespace rerun_logger
