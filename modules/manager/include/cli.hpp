#pragma once

#include <CLI/CLI.hpp>

/// @brief Adds `run`: loads the config and logs camera poses. Then, until
/// shutdown, receives cam_node telegrams while one thread per robot polls its
/// PLC and logs the distance to the closest person.
void run_cmd(CLI::App &app);

/// @brief Adds `pose --id <robot> [--world]`: shows the robot's pose from its
/// PLC in place until Ctrl+C.
/// @details
/// - Default: the PLC values, mm and degrees.
/// - --world: joints and TCP in world frame, meters.
void pose_cmd(CLI::App &app);
