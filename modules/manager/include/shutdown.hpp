#pragma once

#include <atomic>
#include <csignal>

/// Read by every thread.
inline std::atomic<bool> shutdown_requested{false};
// Signal handlers may only use lock-free atomics.
static_assert(std::atomic<bool>::is_always_lock_free);

/// The first signal asks for a clean stop, the second one kills the process.
inline void handle_shutdown(int signal) {
  shutdown_requested = true;
  std::signal(signal, SIG_DFL);
}
