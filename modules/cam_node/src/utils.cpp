#include "utils.hpp"

#include <librealsense2/rs.hpp>

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace {

std::string to_lowercase(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return text;
}

} // namespace

std::vector<StreamProfile>
sort_stream_profiles_by_key(const std::vector<StreamProfile> &profiles,
                            std::string key) {
  key = to_lowercase(key);
  if (key != "all" && key != "fps" && key != "width" && key != "height" &&
      key != "resolution") {
    throw std::invalid_argument("Unknown sort key: " + key);
  }

  auto result = profiles;
  std::stable_sort(result.begin(), result.end(),
                   [&key](const StreamProfile &a, const StreamProfile &b) {
                     if (a.id() != b.id())
                       return a.id() < b.id();
                     if (key == "fps")
                       return a.fps() < b.fps();
                     if (key == "width")
                       return a.width() < b.width();
                     if (key == "height")
                       return a.height() < b.height();
                     if (key == "resolution")
                       return (a.width() * a.height()) <
                              (b.width() * b.height());
                     return false;
                   });
  return result;
}

std::vector<StreamProfile>
filter_stream_profiles(const std::vector<StreamProfile> &profiles,
                       std::string filter) {
  filter = to_lowercase(filter);

  auto result = profiles;
  if (filter == "color" || filter == "depth" || filter == "infrared") {
    const auto type = filter == "color"   ? RS2_STREAM_COLOR
                      : filter == "depth" ? RS2_STREAM_DEPTH
                                          : RS2_STREAM_INFRARED;
    result.erase(std::remove_if(result.begin(), result.end(),
                                [type](const StreamProfile &stream) {
                                  return stream.stream_type() != type;
                                }),
                 result.end());
  } else if (filter != "all") {
    throw std::invalid_argument("Unknown filter: " + filter);
  }
  return result;
}

StreamConfig
highest_resolution_color(const std::vector<StreamProfile> &supported) {
  auto profiles = filter_stream_profiles(supported, "color");
  profiles.erase(std::remove_if(profiles.begin(), profiles.end(),
                                [](const StreamProfile &profile) {
                                  return profile.format() != RS2_FORMAT_RGB8 &&
                                         profile.format() != RS2_FORMAT_BGR8;
                                }),
                 profiles.end());
  if (profiles.empty())
    throw std::runtime_error("Camera has no color stream in RGB8 or BGR8");

  // Stable sorts: by resolution, then by fps.
  profiles = sort_stream_profiles_by_key(profiles, "fps");
  profiles = sort_stream_profiles_by_key(profiles, "resolution");
  // Highest resolution at highest fps is last.
  const auto &highest = profiles.back();
  // The first matching profile has the lowest fps.
  const auto &best = *std::find_if(
      profiles.begin(), profiles.end(), [&highest](const StreamProfile &p) {
        return p.width() == highest.width() && p.height() == highest.height();
      });
  return {rs2_stream_to_string(best.stream_type()), best.width(), best.height(),
          best.fps(), rs2_format_to_string(best.format())};
}
