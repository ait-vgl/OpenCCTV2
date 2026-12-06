#pragma once

namespace opencctv {

// Makes SIGTERM and SIGINT request a stop instead of killing the process; see
// stop_requested() in node.hpp. A second signal ends the process at once, with exit code
// 128 + the signal's number, so a plugin stuck in its own code still ends on a second Ctrl+C.
// Replaces any handlers for the two signals set before. Node() calls this.
void handle_stop_signals();

}  // namespace opencctv
