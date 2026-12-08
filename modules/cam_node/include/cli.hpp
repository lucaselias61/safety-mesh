#pragma once

#include <CLI/CLI.hpp>

/**
 * \brief lists the connected RealSense cameras.
 * \param app The CLI app to which the list command will be added.
 * \note This command will print the serial number and name of each connected
 * RealSense camera.
 */
void list_cmd(CLI::App &app);

/**
 * \brief Runs the detection pipeline for a connected camera by its serial
 * number.
 * \param app The CLI app to which the run command will be added.
 */
void run_cmd(CLI::App &app);

/**
 * \brief Lists the available streams for the connected RealSense cameras.
 * \param app The CLI app to which the streams command will be added.
 */
void streams_cmd(CLI::App &app);

/**
 * \brief Finds a camera's pose in the world frame from the ChArUco board in
 * view, and prints the result.
 * \param app The CLI app to which the calibrate command will be added.
 */
void calibrate_cmd(CLI::App &app);

// Prints the color intrinsics and distortion calibrate uses, as JSON.
void intrinsics_cmd(CLI::App &app);
