#include "transform.hpp"

#include <cmath>
#include <stdexcept>

namespace {

// Allowed error of R * R^T against identity and of det(R) against 1.
constexpr double rotation_tolerance = 1e-3;

} // namespace

void validate_transform(const Transform &t, const std::string &name) {
  if (t[3][0] != 0 || t[3][1] != 0 || t[3][2] != 0 || t[3][3] != 1)
    throw std::runtime_error(name + " last row must be 0 0 0 1");
  for (std::size_t i = 0; i < 3; ++i)
    for (std::size_t j = 0; j < 3; ++j) {
      double dot = 0;
      for (std::size_t k = 0; k < 3; ++k)
        dot += t[i][k] * t[j][k];
      if (std::abs(dot - (i == j ? 1.0 : 0.0)) > rotation_tolerance)
        throw std::runtime_error(name + " rotation is not orthonormal");
    }
  const double det = t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) -
                     t[0][1] * (t[1][0] * t[2][2] - t[1][2] * t[2][0]) +
                     t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0]);
  if (std::abs(det - 1.0) > rotation_tolerance)
    throw std::runtime_error(name + " rotation is a reflection");
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
Transform compose(const Transform &a, const Transform &b) {
  Transform result{};
  for (std::size_t row = 0; row < 4; ++row)
    for (std::size_t column = 0; column < 4; ++column)
      for (std::size_t k = 0; k < 4; ++k)
        result[row][column] += a[row][k] * b[k][column];
  return result;
}

Point3 apply(const Transform &t, const Point3 &p) {
  Point3 result{};
  for (std::size_t row = 0; row < 3; ++row)
    result[row] =
        t[row][0] * p[0] + t[row][1] * p[1] + t[row][2] * p[2] + t[row][3];
  return result;
}
