# OpenCCTV 2

An open-source, plugin-based video analytics platform. Video sources, analytics and outputs are all plugins. You wire them into a pipeline, and you can watch every video stream in the pipeline live in a browser.

OpenCCTV 2 is a ground-up rewrite of [OpenCCTV](https://github.com/ait-vgl) (2014–2016, Vision and Graphics Lab, Asian Institute of Technology). It keeps the original idea and replaces the internals with today's tools. Project page and credits: <https://ait-vgl.github.io/opencctv2/>.

> **Status: Milestone 1 in progress.** There is nothing to run yet. The work is planned in small steps in [Milestone 1](https://github.com/ait-vgl/OpenCCTV2/milestone/1).

## How it works

- **Everything is a plugin.** A *source* produces video, an *analytic* turns video into new video (for example, with motion boxes drawn on it), and a *sink* consumes video. Each node of a pipeline runs in its own container.
- **A pipeline is a graph.** You describe which plugin outputs feed which inputs in a JSON file, and the `opencctv` command starts it.
- **One media server carries all video.** Every video output in the pipeline is a live stream on [MediaMTX](https://github.com/bluenviron/mediamtx), so any of them can be opened in a browser over WebRTC.

```mermaid
flowchart LR
  src["source<br/>test-pattern"] -- video --> hub(("MediaMTX"))
  hub -- video --> ana["analytic<br/>motion"]
  ana -- annotated video --> hub
  hub -- video --> sink["sink<br/>snapshot"]
  hub -. WebRTC .-> browser["browser"]
```

Read more in [docs/architecture.md](docs/architecture.md).

## What Milestone 1 delivers

A developer can:

1. build the plugin images with `opencctv build`;
2. describe a pipeline in a JSON file: a simulated camera, a motion analytic and a snapshot sink;
3. check it with `opencctv validate` and start it with `opencctv deploy`;
4. watch the camera and the annotated video in a browser;
5. see each node's state with `opencctv status`, and stop the pipeline with `opencctv stop`;
6. write a new plugin in C++ from a template.

## Repository layout

Planned for Milestone 1. Folders appear as their pull requests land.

```
OpenCCTV2/
├── docs/        architecture, plugin contract, graph format, decisions
├── spec/        JSON Schemas for plugin manifests and pipeline graphs
├── sdk/cpp/     libopencctv, the C++ plugin SDK, and its base image
├── plugins/
│   ├── source/      test-pattern
│   ├── analytic/    motion
│   └── sink/        snapshot
├── templates/   cpp-plugin: copy it to start a plugin
├── cli/         the opencctv command (Python)
├── examples/    sample pipeline graphs
└── deploy/      Docker Compose dev stack
```

## Documentation

- [Architecture](docs/architecture.md)
- [Plugin contract](docs/plugin-contract.md): what a plugin's `plugin.json` says
- [Graph format](docs/graph-format.md): how a pipeline is written, and the rules it must follow
- [C++ SDK](sdk/cpp/README.md): building plugins in C++
- [Decision 0001: what Milestone 0 showed about the video loop](docs/decisions/0001-video-loop.md)

## License

[Apache License 2.0](LICENSE)
