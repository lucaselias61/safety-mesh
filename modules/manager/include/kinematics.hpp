#pragma once

#include "transform.hpp"

#include <string>
#include <vector>

/// One joint in standard Denavit-Hartenberg form.
/// - Link transform: Rot_z(theta) Trans_z(d) Trans_x(a) Rot_x(alpha).
/// - theta = joint angle + theta_offset_deg.
struct DhJoint {
  std::string name;
  double a_m;
  double alpha_deg;
  double d_m;
  double theta_offset_deg;
};

/// @brief Positions of the joint frames in the world.
/// @param joints_deg Joint angles in degrees. Extra angles are ignored.
/// @return Robot base origin, then the frame origin at the end of each link.
/// @throws std::invalid_argument if there are fewer angles than DH joints.
std::vector<Point3> joint_positions(const std::vector<DhJoint> &dh,
                                    const std::vector<double> &joints_deg,
                                    const Transform &base_to_world);
