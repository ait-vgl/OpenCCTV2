# Architecture

This page describes OpenCCTV 2 as planned for Milestone 1: plugins, one media server, and a command-line tool. Later milestones add a web editor, events and real cameras on top of the same parts (see [Later](#later)).

## The parts

```mermaid
flowchart TB
  cli["opencctv CLI"] -- "starts and stops containers" --> docker[("Docker")]
  subgraph net ["Docker network: opencctv"]
    src["source plugin"] -- RTSP publish --> mtx(("MediaMTX"))
    mtx -- RTSP read --> ana["analytic plugin"]
    ana -- RTSP publish --> mtx
    mtx -- RTSP read --> sink["sink plugin"]
  end
  docker -.-> src & ana & sink
  mtx -. WebRTC .-> browser["browser"]
```

| Part | What it does |
|---|---|
| **Plugins** | Containers that read and write video. A plugin knows nothing about the pipeline: it is given the stream addresses of its inputs and outputs, and its configuration. |
| **MediaMTX** | The one media server. Every video output in a pipeline is a stream on it. It also serves each stream to browsers over WebRTC. |
| **`opencctv` CLI** | Checks a pipeline file, then starts one container per node and gives each its addresses and configuration. It keeps no state of its own: it finds running pipelines by their Docker labels. |
| **C++ SDK** (`libopencctv`) | What plugins are built on. It reads, decodes, encodes and publishes video, and reconnects on its own when a stream drops. |

## Plugins

Every plugin is one of three kinds:

| Kind | Inputs | Outputs | Milestone 1 example |
|---|---|---|---|
| **source** | none | video | `test-pattern`: a simulated camera with moving shapes |
| **analytic** | video | video | `motion`: draws boxes around moving regions |
| **sink** | video | none | `snapshot`: saves a JPEG every few seconds |

A plugin is a container image plus a manifest, `plugin.json`. The manifest gives the plugin's name, version, kind, image, input and output ports, and a JSON Schema for its configuration (`config`). In Milestone 1 every port carries video. The fields are described in [plugin-contract.md](plugin-contract.md).

A plugin receives everything through environment variables:

| Variable | Holds |
|---|---|
| `OPENCCTV_NODE` | the node's id, for example `motion1` |
| `OPENCCTV_IN_<PORT>` | the stream address of each input port, for example `OPENCCTV_IN_VIDEO` |
| `OPENCCTV_OUT_<PORT>` | the stream address of each output port |
| `OPENCCTV_CONFIG` | the node's configuration, as JSON |

The SDK reads them, so plugin code never does. A C++ plugin is a plain loop:

```cpp
int main() {
  opencctv::Node node;                    // reads the environment and configuration
  auto in  = node.input("video");
  auto out = node.output("video");
  while (auto frame = in.read()) {        // waits for a frame and reconnects on its own;
                                          // returns nothing once the node is stopped
    // ...process the frame...
    out.write(*frame);
  }
}
```

## Pipelines

A pipeline is a graph in a JSON file; this project uses the two words for the same thing. Nodes are configured plugin instances: two nodes can use the same plugin. Wires connect an output port to an input port.

```json
{
  "name": "demo",
  "nodes": [
    {"id": "cam1",    "plugin": "test-pattern"},
    {"id": "motion1", "plugin": "motion", "config": {"min_area": 500}},
    {"id": "snap1",   "plugin": "snapshot"}
  ],
  "wires": [
    {"from": "cam1.video",    "to": "motion1.video"},
    {"from": "motion1.video", "to": "snap1.video"}
  ]
}
```

```mermaid
flowchart LR
  cam1["cam1<br/>test-pattern"] -- video --> motion1["motion1<br/>motion"] -- video --> snap1["snap1<br/>snapshot"]
```

Rules a valid graph follows:

- every input has exactly one wire; an output can feed any number of inputs, or none;
- the port types at both ends of a wire match;
- there are no cycles.

The full format and every rule are in [graph-format.md](graph-format.md).

### Stream names

Each output port becomes one stream on MediaMTX, named `<graph>/<node>/<port>`, however many inputs it feeds. In the example, `motion1`'s output is `demo/motion1/video`, and a browser can play it at `http://localhost:8889/demo/motion1/video`. Names follow from the graph, so nothing has to be looked up or stored.

## Running a pipeline

Once, before anything else:

- start the dev stack with `docker compose up` in `deploy/compose/`. It runs MediaMTX on the `opencctv` Docker network;
- build the plugin images with `opencctv build plugins/`.

Then `opencctv deploy demo.json` does this:

```mermaid
sequenceDiagram
  actor dev as Developer
  participant cli as opencctv CLI
  participant docker as Docker
  participant p as Plugins
  participant mtx as MediaMTX
  dev->>cli: opencctv deploy demo.json
  cli->>cli: check the graph against the schemas and rules
  cli->>docker: start one container per node
  docker->>p: start, with addresses and configuration
  p->>mtx: publish outputs, read inputs
  cli-->>dev: browser links for every video output
```

1. **Check.** The graph is validated, and each node's configuration is checked against its plugin's schema. Nothing starts if anything is wrong, or if MediaMTX isn't running.
2. **Start.** One container per node joins the `opencctv` network. It is labelled with the graph, node and plugin names, and restarts if it crashes. Sinks get the folder `./data/<graph>/` mounted at `/data`, so snapshots land there.
3. **Run.** Plugins publish their outputs and read their inputs. Start order doesn't matter: a plugin whose input isn't there yet keeps retrying.
4. **Watch.** The CLI prints a browser link for every video output.

`opencctv status` reports each container's state, and `opencctv stop demo` stops and removes them.

## Later

| Milestone | Adds |
|---|---|
| 2 | An API service and a web editor for drawing pipelines, with live video on every wire |
| 3 | Events over NATS: detection results, heartbeats, overlays drawn in the browser, webhook and database sinks |
| 4 | Real cameras (RTSP, ONVIF) and real detectors (ONNX Runtime) |
| 5 | Python plugins, on the same C++ core |

Why the video path is built this way, and how fast it is, is in [decision 0001](decisions/0001-video-loop.md).
