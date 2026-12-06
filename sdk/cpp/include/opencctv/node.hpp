#pragma once

#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

#include "opencctv/input.hpp"
#include "opencctv/output.hpp"

namespace opencctv {

// Raised when the environment a plugin was started with breaks the plugin contract.
class ContractError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Environment variables, by name.
using Environment = std::map<std::string, std::string>;

// True once the plugin has been asked to stop: by SIGTERM, which `opencctv stop` and
// `docker stop` send, or by Ctrl+C. Node() sets this up. From then on Input::read() returns
// std::nullopt, so a plugin that reads video ends its loop by itself. A source plugin, which
// has no input, checks this instead:
//
//   while (!opencctv::stop_requested()) { ...make a frame, write it... }
bool stop_requested();

// What a plugin knows about itself when it starts: its node id, its settings and the stream
// URL of each of its ports. All of it comes from environment variables set by the opencctv
// CLI (see docs/plugin-contract.md):
//
//   OPENCCTV_NODE         the node id, e.g. motion1
//   OPENCCTV_CONFIG       the node's settings as a JSON object, defaults already filled in
//   OPENCCTV_IN_<PORT>    the stream URL of input port <port>, e.g. OPENCCTV_IN_VIDEO
//   OPENCCTV_OUT_<PORT>   the stream URL of output port <port>
class Node {
 public:
  // Reads the process environment. If it breaks the contract, prints the reason to stderr
  // and exits with code 2, so a misconfigured plugin stops at once with a clear message.
  // The same happens if the plugin later asks for a port it wasn't given.
  // Also makes SIGTERM and Ctrl+C request a stop, replacing any handlers the plugin set for
  // them before; see stop_requested(). A second signal ends the plugin at once.
  Node();

  // For tests: reads the given variables instead of the process environment, and throws
  // ContractError instead of exiting. Plugins use Node().
  static Node from(const Environment& env);

  const std::string& id() const { return id_; }

  // The node's settings. Always a JSON object; {} if the plugin has no settings.
  // Read a setting with config().at("min_area").get<int>(): it throws if the setting is
  // missing, where config()["min_area"] would not.
  const nlohmann::json& config() const { return config_; }

  // Reads video from an input port, by its name in plugin.json, e.g. "video". Every call for
  // the same port returns the same Input.
  Input& input(const std::string& port);

  // Publishes video to an output port, by its name in plugin.json, e.g. "video". Every call
  // for the same port returns the same Output, so node.output("video").write(frame) in a loop
  // is fine.
  Output& output(const std::string& port);

  // The stream URL of an input or output port, by its name in plugin.json.
  const std::string& input_url(const std::string& port) const;
  const std::string& output_url(const std::string& port) const;

 private:
  Node(const Environment& env, bool exit_on_error);
  [[noreturn]] void fail(const std::string& message) const;

  bool exit_on_error_;
  std::string id_;
  nlohmann::json config_;
  std::map<std::string, std::string> inputs_;   // port name -> stream URL
  std::map<std::string, std::string> outputs_;  // port name -> stream URL
  std::map<std::string, Input> open_inputs_;    // port name -> its Input, once asked for
  std::map<std::string, Output> open_outputs_;  // port name -> its Output, once asked for
};

}  // namespace opencctv
