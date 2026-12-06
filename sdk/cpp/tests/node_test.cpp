#include "opencctv/node.hpp"

#include <gtest/gtest.h>

#include <csignal>
#include <cstdlib>
#include <string>

namespace opencctv {
namespace {

// The environment the CLI gives an analytic node with one input and one output.
Environment analytic_environment() {
  return {
      {"OPENCCTV_NODE", "motion1"},
      {"OPENCCTV_CONFIG", R"({"min_area": 500, "history": 500})"},
      {"OPENCCTV_IN_VIDEO", "rtsp://mediamtx:8554/demo/cam1/video"},
      {"OPENCCTV_OUT_VIDEO", "rtsp://mediamtx:8554/demo/motion1/video"},
      {"PATH", "/usr/bin"},  // unrelated variables are ignored
  };
}

// The ContractError message from building a Node out of env; fails the test if there is none.
std::string contract_error(const Environment& env) {
  try {
    Node::from(env);
  } catch (const ContractError& e) {
    return e.what();
  }
  ADD_FAILURE() << "expected a ContractError";
  return "";
}

TEST(Node, ReadsIdConfigAndPorts) {
  Node node = Node::from(analytic_environment());
  EXPECT_EQ(node.id(), "motion1");
  EXPECT_EQ(node.config().at("min_area").get<int>(), 500);
  EXPECT_EQ(node.config().at("history").get<int>(), 500);
  EXPECT_EQ(node.input_url("video"), "rtsp://mediamtx:8554/demo/cam1/video");
  EXPECT_EQ(node.output_url("video"), "rtsp://mediamtx:8554/demo/motion1/video");
}

TEST(Node, InputReadsThePortsUrl) {
  Node node = Node::from(analytic_environment());
  EXPECT_EQ(node.input("video").url(), "rtsp://mediamtx:8554/demo/cam1/video");
  EXPECT_EQ(&node.input("video"), &node.input("video"));  // one reader per port
  EXPECT_THROW(node.input("audio"), ContractError);
}

TEST(Node, OutputPublishesToThePortsUrl) {
  Node node = Node::from(analytic_environment());
  EXPECT_EQ(node.output("video").url(), "rtsp://mediamtx:8554/demo/motion1/video");
  EXPECT_EQ(&node.output("video"), &node.output("video"));  // one publisher per port
  EXPECT_THROW(node.output("annotated"), ContractError);
}

TEST(Node, PortNamesAreLowerCaseWithUnderscores) {
  auto env = analytic_environment();
  env["OPENCCTV_IN_LEFT_EYE2"] = "rtsp://mediamtx:8554/demo/left/video";
  Node node = Node::from(env);
  EXPECT_EQ(node.input_url("left_eye2"), "rtsp://mediamtx:8554/demo/left/video");
}

TEST(Node, EmptyConfigObjectIsFine) {
  auto env = analytic_environment();
  env["OPENCCTV_CONFIG"] = "{}";
  EXPECT_TRUE(Node::from(env).config().empty());
}

TEST(Node, SourceHasNoInputs) {
  Environment env = {
      {"OPENCCTV_NODE", "cam1"},
      {"OPENCCTV_CONFIG", "{}"},
      {"OPENCCTV_OUT_VIDEO", "rtsp://mediamtx:8554/demo/cam1/video"},
  };
  Node node = Node::from(env);
  EXPECT_EQ(node.output_url("video"), "rtsp://mediamtx:8554/demo/cam1/video");
  EXPECT_THROW(node.input_url("video"), ContractError);
}

TEST(Node, MissingNodeId) {
  auto env = analytic_environment();
  env.erase("OPENCCTV_NODE");
  EXPECT_EQ(contract_error(env), "OPENCCTV_NODE is not set");
}

TEST(Node, EmptyNodeId) {
  auto env = analytic_environment();
  env["OPENCCTV_NODE"] = "";
  EXPECT_EQ(contract_error(env), "OPENCCTV_NODE is empty");
}

TEST(Node, MissingConfig) {
  auto env = analytic_environment();
  env.erase("OPENCCTV_CONFIG");
  EXPECT_EQ(contract_error(env), "OPENCCTV_CONFIG is not set");
}

TEST(Node, EmptyConfig) {
  auto env = analytic_environment();
  env["OPENCCTV_CONFIG"] = "";
  EXPECT_EQ(contract_error(env), "OPENCCTV_CONFIG is empty");
}

TEST(Node, ConfigIsNotJson) {
  auto env = analytic_environment();
  env["OPENCCTV_CONFIG"] = "min_area=500";
  EXPECT_TRUE(contract_error(env).starts_with("OPENCCTV_CONFIG is not valid JSON: "));
}

TEST(Node, ConfigIsNotAnObject) {
  auto env = analytic_environment();
  env["OPENCCTV_CONFIG"] = "[500]";
  EXPECT_TRUE(contract_error(env).starts_with("OPENCCTV_CONFIG must be a JSON object"));
}

TEST(Node, EmptyInputUrl) {
  auto env = analytic_environment();
  env["OPENCCTV_IN_VIDEO"] = "";
  EXPECT_EQ(contract_error(env), "OPENCCTV_IN_VIDEO is empty");
}

TEST(Node, EmptyOutputUrl) {
  auto env = analytic_environment();
  env["OPENCCTV_OUT_VIDEO"] = "";
  EXPECT_EQ(contract_error(env), "OPENCCTV_OUT_VIDEO is empty");
}

TEST(Node, PortNameNotUpperCase) {
  auto env = analytic_environment();
  env["OPENCCTV_IN_video"] = "rtsp://mediamtx:8554/demo/cam1/video";
  EXPECT_TRUE(contract_error(env).starts_with("OPENCCTV_IN_video: "));
}

TEST(Node, PortNameWithHyphen) {
  auto env = analytic_environment();
  env["OPENCCTV_OUT_VIDEO-OUT"] = "rtsp://mediamtx:8554/demo/motion1/video-out";
  EXPECT_TRUE(contract_error(env).starts_with("OPENCCTV_OUT_VIDEO-OUT: "));
}

TEST(Node, PortNameStartingWithDigit) {
  auto env = analytic_environment();
  env["OPENCCTV_IN_2ND"] = "rtsp://mediamtx:8554/demo/cam2/video";
  EXPECT_TRUE(contract_error(env).starts_with("OPENCCTV_IN_2ND: "));
}

TEST(Node, PrefixWithoutPortName) {
  auto env = analytic_environment();
  env["OPENCCTV_IN_"] = "rtsp://mediamtx:8554/demo/cam1/video";
  EXPECT_TRUE(contract_error(env).starts_with("OPENCCTV_IN_: "));
}

TEST(Node, UnknownInputPortNamesTheVariable) {
  Node node = Node::from(analytic_environment());
  try {
    node.input_url("audio");
    FAIL() << "expected a ContractError";
  } catch (const ContractError& e) {
    EXPECT_STREQ(e.what(), "this node has no input port 'audio': OPENCCTV_IN_AUDIO is not set");
  }
}

TEST(Node, UnknownOutputPortNamesTheVariable) {
  Node node = Node::from(analytic_environment());
  try {
    node.output_url("annotated");
    FAIL() << "expected a ContractError";
  } catch (const ContractError& e) {
    EXPECT_STREQ(e.what(),
                 "this node has no output port 'annotated': OPENCCTV_OUT_ANNOTATED is not set");
  }
}

// Node() reads the real process environment. Each death test changes the environment inside
// the child process it forks, so the test process's own environment stays as it was.

TEST(NodeDeathTest, ReadsTheProcessEnvironment) {
  EXPECT_EXIT(
      {
        setenv("OPENCCTV_NODE", "motion1", 1);
        setenv("OPENCCTV_CONFIG", R"({"min_area": 500})", 1);
        setenv("OPENCCTV_IN_VIDEO", "rtsp://mediamtx:8554/demo/cam1/video?x=1", 1);
        Node node;
        bool ok = node.id() == "motion1" && node.config().at("min_area") == 500 &&
                  node.input_url("video") == "rtsp://mediamtx:8554/demo/cam1/video?x=1";
        std::exit(ok ? 0 : 1);
      },
      testing::ExitedWithCode(0), "");
}

TEST(NodeDeathTest, SigtermRequestsAStop) {
  EXPECT_EXIT(
      {
        setenv("OPENCCTV_NODE", "cam1", 1);
        setenv("OPENCCTV_CONFIG", "{}", 1);
        Node node;
        bool before = stop_requested();
        raise(SIGTERM);  // without Node(), this would kill the process
        std::exit(!before && stop_requested() ? 0 : 1);
      },
      testing::ExitedWithCode(0), "");
}

TEST(NodeDeathTest, ContractErrorExitsWithCode2AndAClearMessage) {
  EXPECT_EXIT(
      {
        unsetenv("OPENCCTV_NODE");
        Node node;
      },
      testing::ExitedWithCode(2), "opencctv: OPENCCTV_NODE is not set");
}

TEST(NodeDeathTest, UnknownPortExitsWithCode2) {
  EXPECT_EXIT(
      {
        setenv("OPENCCTV_NODE", "cam1", 1);
        setenv("OPENCCTV_CONFIG", "{}", 1);
        Node node;
        node.input_url("video");
      },
      testing::ExitedWithCode(2), "opencctv: this node has no input port 'video'");
}

}  // namespace
}  // namespace opencctv
