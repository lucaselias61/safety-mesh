#pragma once

#include "stream.hpp"

#include <string>
#include <vector>

// Always sorts by ID; "fps", "width", "height" or "resolution" sort within each
// ID. The key "all" sorts by ID only. Keys are case-insensitive. Throws
// std::invalid_argument if the key is unknown.
std::vector<StreamProfile>
sort_stream_profiles_by_key(const std::vector<StreamProfile> &profiles,
                            std::string key);

// Filters stream profiles by the given type.
// The filter can be "all", "color", "depth", or "infrared".
// Throws std::invalid_argument if the filter is unknown.
std::vector<StreamProfile>
filter_stream_profiles(const std::vector<StreamProfile> &profiles,
                       std::string filter);
