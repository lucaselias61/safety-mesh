#pragma once

// One palette for cam_node and manager, so the same thing has the same color
// in every view.

#include <rerun.hpp>

#include <cstdint>
#include <string>

namespace rerun_logger {

/// An opaque color. constexpr, so the palette needs no static initialization.
struct Rgb {
  std::uint8_t r;
  std::uint8_t g;
  std::uint8_t b;

  // Implicit, so a palette entry works wherever Rerun takes a color.
  operator rerun::components::Color() const { return {r, g, b}; }
};

/// The base colors, by name.
struct Colors {
  static constexpr Rgb GRAY{150, 150, 150};
  static constexpr Rgb RED{230, 80, 60};
  static constexpr Rgb ORANGE{240, 150, 40};
  static constexpr Rgb DARK_ORANGE{200, 110, 0};
  static constexpr Rgb AMBER{255, 140, 0};
  static constexpr Rgb YELLOW{255, 210, 0};
  static constexpr Rgb GREEN{70, 180, 90};
  static constexpr Rgb BLUE{70, 130, 230};
  static constexpr Rgb PURPLE{160, 90, 210};
  static constexpr Rgb PINK{255, 40, 120};
  static constexpr Rgb CYAN{0, 200, 230};
  static constexpr Rgb TEAL{0, 140, 160};
};

/// Colors of what the nodes log, by meaning.
struct RerunColors {
  // Loop timings and rates, in the health plots.
  static constexpr Rgb wait = Colors::ORANGE; // Idle.
  static constexpr Rgb detect = Colors::RED;
  static constexpr Rgb deproject = Colors::GRAY;
  static constexpr Rgb log = Colors::BLUE;
  static constexpr Rgb age = Colors::PURPLE;
  static constexpr Rgb fps = Colors::GREEN;
  static constexpr Rgb read = Colors::RED;     // Robot pose over ADS.
  static constexpr Rgb period = Colors::GREEN; // Between two robot polls.

  // People, in the color image and in 3D.
  static constexpr Rgb person_keypoint = Colors::CYAN;
  static constexpr Rgb person_limb = Colors::TEAL;

  // Robots and distances, in the world view.
  static constexpr Rgb robot_joint = Colors::AMBER;
  static constexpr Rgb robot_link = Colors::DARK_ORANGE;
  static constexpr Rgb robot_tcp = Colors::YELLOW;
  static constexpr Rgb closest_points = Colors::PINK;
};

/// @brief Style of one plotted series: its line color and legend name.
/// @details Log once with log_static on the series' path.
inline rerun::SeriesLines series_line(const Rgb &color,
                                      const std::string &name) {
  return rerun::SeriesLines()
      .with_colors(rerun::components::Color(color))
      .with_names(rerun::components::Name(name));
}

} // namespace rerun_logger
