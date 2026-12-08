#include "camera.hpp"
#include "cli.hpp"
#include "shutdown.hpp"
#include "version.hpp"

#include <CLI/CLI.hpp>

#include <cstdio>
#include <exception>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char *argv[]) try {
  // Line buffered, so docker logs shows each line at once.
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  std::signal(SIGINT, handle_shutdown);  // Ctrl+C
  std::signal(SIGTERM, handle_shutdown); // Docker stop

  CLI::App app{"RealSense camera node", "cam_node"};
  app.set_version_flag("--version", CAM_NODE_VERSION);
  app.require_subcommand(1);

  list_cmd(app);
  run_cmd(app);
  streams_cmd(app);
  calibrate_cmd(app);
  intrinsics_cmd(app);

  try {
    // CLI11 expects the arguments in reverse order, without the program name.
    std::vector<std::string> args(std::make_reverse_iterator(argv + argc),
                                  std::make_reverse_iterator(argv + 1));
    app.parse(std::move(args));
  } catch (const CLI::ParseError &error) {
    return app.exit(error);
  }
  return 0;
} catch (const rs2::error &error) {
  std::cerr << "(RealSense error): " << error.get_failed_function() << "("
            << error.get_failed_args() << "): " << error.what() << '\n';
  return 1;
} catch (const std::exception &error) {
  std::cerr << "(Camera Node error): " << error.what() << '\n';
  return 1;
} catch (...) {
  std::cerr << "(Camera Node error): Unknown exception\n";
  return 1;
}
