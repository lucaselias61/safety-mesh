#pragma once

#include <array>
#include <cstddef>
#include <string>

/// 3D point, meters.
using Point3 = std::array<double, 3>;

/// 4x4 rigid transform as rows, meters.
using Transform = std::array<std::array<double, 4>, 4>;

inline constexpr Transform identity_transform{
    {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

/// @return a * b. Applies b first, then a.
// Same types by nature: the order is the matrix product.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
Transform compose(const Transform &a, const Transform &b);

/// @return The point moved by the transform.
Point3 apply(const Transform &t, const Point3 &p);

/// @brief Checks a rigid transform: last row 0 0 0 1, rotation orthonormal
/// and not a reflection.
/// @param name Name for error messages, e.g. "camera_to_world".
/// @throws std::runtime_error if any check fails.
void validate_transform(const Transform &t, const std::string &name);
