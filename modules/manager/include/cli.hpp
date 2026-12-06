#pragma once

#include <CLI/CLI.hpp>

/// @brief Adds `run`: loads the config and logs camera poses. Then, until
/// shutdown, receives cam_node telegrams while one thread per robot polls its
/// PLC and logs the distance to the closest person.
void run_cmd(CLI::App &app);

/// @brief Adds `pose --id <robot>`: shows the robot's pose from its PLC on one
/// updating line until Ctrl+C.
void pose_cmd(CLI::App &app);
