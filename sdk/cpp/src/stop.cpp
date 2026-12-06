#include "stop.hpp"

#include <unistd.h>

#include <atomic>
#include <csignal>

#include "opencctv/node.hpp"

namespace opencctv {
namespace {

// Set from a signal handler, so it must be a lock-free atomic.
std::atomic<bool> stop{false};
static_assert(std::atomic<bool>::is_always_lock_free);

// The first signal asks to stop. A second one ends the process at once, the way an unhandled
// signal would: the kernel won't do that itself for a container's first process (PID 1).
extern "C" void on_stop_signal(int number) {
  if (stop.exchange(true)) _exit(128 + number);
}

}  // namespace

void handle_stop_signals() {
  struct sigaction action = {};
  action.sa_handler = on_stop_signal;
  action.sa_flags = SA_RESTART;  // the plugin's own system calls carry on after a signal
  sigemptyset(&action.sa_mask);
  sigaction(SIGTERM, &action, nullptr);
  sigaction(SIGINT, &action, nullptr);
}

bool stop_requested() { return stop; }

}  // namespace opencctv
