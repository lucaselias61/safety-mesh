#pragma once

#include <CLI/CLI.hpp>

/// @brief Adds `run`: loads the config and logs camera poses. Then, until
/// shutdown, receives cam_node telegrams while one thread per robot polls its
/// PLC and logs the distance to the closest person.
void run_cmd(CLI::App &app);
