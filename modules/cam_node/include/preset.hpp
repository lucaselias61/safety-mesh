// RealSense advanced-mode preset, in the RealSense Viewer JSON layout.
// - Can hold depth parameters and sensor controls, color included.
#pragma once

#include "config.hpp"

#include <librealsense2/rs.hpp>

#include <string>

namespace preset {

// Returns the preset as plain JSON, comments removed.
//
// - librealsense does not accept comments, so they are removed here.
//
// Throws std::runtime_error if the text is not a JSON object.
std::string parse(const std::string &text);

// Returns the preset file as plain JSON.
// Throws std::runtime_error if the file is missing or invalid.
std::string read(const Path &path);

// Loads the preset into the camera.
//
// - Keys missing from the preset keep the camera's current values.
// - Needs advanced mode. If it is off, it is turned on and the camera restarts.
//
// Throws std::runtime_error if advanced mode was off.
// Throws rs2::error if the camera rejects the preset.
void apply(const rs2::device &device, const std::string &json);

} // namespace preset
