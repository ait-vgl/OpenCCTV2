#include "opencctv/node.hpp"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string_view>

#include "log.hpp"
#include "stop.hpp"

extern char** environ;  // the process environment, from the C library

namespace opencctv {
namespace {

constexpr std::string_view kInputPrefix = "OPENCCTV_IN_";
constexpr std::string_view kOutputPrefix = "OPENCCTV_OUT_";

Environment process_environment() {
  Environment env;
  for (char** entry = environ; *entry != nullptr; ++entry) {
    std::string_view text(*entry);
    auto equals = text.find('=');
    if (equals != std::string_view::npos) {
      env.emplace(text.substr(0, equals), text.substr(equals + 1));
    }
  }
  return env;
}

// The value of a variable that must be set and not empty.
const std::string& require(const Environment& env, const std::string& name) {
  auto found = env.find(name);
  if (found == env.end()) throw ContractError(name + " is not set");
  if (found->second.empty()) throw ContractError(name + " is empty");
  return found->second;
}

std::string to_upper(std::string text) {
  for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return text;
}

// Turns the <PORT> part of OPENCCTV_IN_<PORT> into the port's name in plugin.json:
// VIDEO -> video, LEFT_EYE -> left_eye. Port names are [a-z][a-z0-9_]*.
std::string port_name(const std::string& variable, std::string_view suffix) {
  bool valid = !suffix.empty() && std::isupper(static_cast<unsigned char>(suffix[0]));
  std::string name;
  for (char c : suffix) {
    auto u = static_cast<unsigned char>(c);
    valid = valid && (std::isupper(u) || std::isdigit(u) || c == '_');
    name += static_cast<char>(std::tolower(u));
  }
  if (!valid) {
    throw ContractError(variable +
                        ": the part after the prefix must be a port name in upper case, "
                        "such as VIDEO");
  }
  return name;
}

}  // namespace

Node::Node() : Node(process_environment(), /*exit_on_error=*/true) { handle_stop_signals(); }

Node Node::from(const Environment& env) { return Node(env, /*exit_on_error=*/false); }

Node::Node(const Environment& env, bool exit_on_error) : exit_on_error_(exit_on_error) {
  try {
    id_ = require(env, "OPENCCTV_NODE");

    std::string config_text = require(env, "OPENCCTV_CONFIG");
    try {
      config_ = nlohmann::json::parse(config_text);
    } catch (const nlohmann::json::parse_error& e) {
      throw ContractError(std::string("OPENCCTV_CONFIG is not valid JSON: ") + e.what());
    }
    if (!config_.is_object()) {
      throw ContractError("OPENCCTV_CONFIG must be a JSON object, such as {} or {\"fps\": 25}");
    }

    for (const auto& [variable, url] : env) {
      std::string_view name(variable);
      bool is_input = name.starts_with(kInputPrefix);
      bool is_output = name.starts_with(kOutputPrefix);
      if (!is_input && !is_output) continue;
      if (url.empty()) throw ContractError(variable + " is empty");
      if (is_input) {
        inputs_[port_name(variable, name.substr(kInputPrefix.size()))] = url;
      } else {
        outputs_[port_name(variable, name.substr(kOutputPrefix.size()))] = url;
      }
    }
  } catch (const ContractError& e) {
    fail(e.what());
  }
}

const std::string& Node::input_url(const std::string& port) const {
  auto found = inputs_.find(port);
  if (found == inputs_.end()) {
    fail("this node has no input port '" + port + "': " + std::string(kInputPrefix) +
         to_upper(port) + " is not set");
  }
  return found->second;
}

const std::string& Node::output_url(const std::string& port) const {
  auto found = outputs_.find(port);
  if (found == outputs_.end()) {
    fail("this node has no output port '" + port + "': " + std::string(kOutputPrefix) +
         to_upper(port) + " is not set");
  }
  return found->second;
}

Input& Node::input(const std::string& port) {
  auto found = open_inputs_.find(port);
  if (found == open_inputs_.end()) {
    found = open_inputs_.emplace(port, Input(input_url(port))).first;
  }
  return found->second;
}

Output& Node::output(const std::string& port) {
  auto found = open_outputs_.find(port);
  if (found == open_outputs_.end()) {
    found = open_outputs_.emplace(port, Output(output_url(port))).first;
  }
  return found->second;
}

const nlohmann::json& Node::find_setting(const std::string& name) const {
  auto found = config_.find(name);
  if (found == config_.end()) fail("setting \"" + name + "\" is missing from OPENCCTV_CONFIG");
  return *found;
}

void Node::wrong_setting(const std::string& name, const nlohmann::json& value,
                         const std::string& what) const {
  fail("setting \"" + name + "\" must be " + what + ", not " + value.dump());
}

template <>
int Node::setting<int>(const std::string& name) const {
  const nlohmann::json& value = find_setting(name);
  if (value.is_number()) {
    double number = value.get<double>();
    if (number == std::trunc(number) && number >= std::numeric_limits<int>::min() &&
        number <= std::numeric_limits<int>::max()) {
      return static_cast<int>(number);
    }
  }
  wrong_setting(name, value, "an integer from -2147483648 to 2147483647");
}

template <>
double Node::setting<double>(const std::string& name) const {
  const nlohmann::json& value = find_setting(name);
  if (!value.is_number()) wrong_setting(name, value, "a number");
  return value.get<double>();
}

template <>
bool Node::setting<bool>(const std::string& name) const {
  const nlohmann::json& value = find_setting(name);
  if (!value.is_boolean()) wrong_setting(name, value, "true or false");
  return value.get<bool>();
}

template <>
std::string Node::setting<std::string>(const std::string& name) const {
  const nlohmann::json& value = find_setting(name);
  if (!value.is_string()) wrong_setting(name, value, "a string");
  return value.get<std::string>();
}

void Node::fail(const std::string& message) const {
  if (!exit_on_error_) throw ContractError(message);
  log(message);
  std::exit(2);
}

}  // namespace opencctv
