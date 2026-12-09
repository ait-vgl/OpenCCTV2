# Plugin contract

A plugin is a container image plus a manifest. This page describes both halves of the contract: the manifest, which says what the plugin is, and the environment variables a running plugin is started with.

## The manifest: `plugin.json`

Every plugin folder has a `plugin.json` that says what the plugin is. The CLI reads it to check pipelines before starting anything, and the web editor (Milestone 2) will use it to draw the plugin and its settings form.

```json
{
  "name": "motion",
  "version": "0.1.0",
  "kind": "analytic",
  "image": "opencctv/motion:0.1.0",
  "inputs":  [{"name": "video", "type": "video"}],
  "outputs": [{"name": "video", "type": "video"}],
  "config": {
    "type": "object",
    "properties": {
      "min_area": {"type": "integer", "minimum": 1, "default": 500},
      "history":  {"type": "integer", "minimum": 10, "default": 500}
    },
    "additionalProperties": false
  }
}
```

| Field | Required | What it holds |
|---|---|---|
| `name` | yes | The name pipelines use to pick this plugin. Lowercase letters, digits and hyphens, starting with a letter: `motion`, `test-pattern`. |
| `version` | yes | The plugin's version, in [semantic versioning](https://semver.org): `0.1.0`, `1.2.0-beta.1`. |
| `kind` | yes | `source`, `analytic` or `sink` (see below). |
| `image` | yes | The container image that runs the plugin: `opencctv/motion:0.1.0`. |
| `inputs` | by kind | The ports the plugin reads from. |
| `outputs` | by kind | The ports the plugin writes to. |
| `config` | no | A JSON Schema for the plugin's settings. Leave it out if the plugin has none. |

No other fields are allowed, so a misspelt field name is caught rather than silently ignored.

### Kinds

| Kind | `inputs` | `outputs` |
|---|---|---|
| `source` | none | at least one |
| `analytic` | at least one | at least one |
| `sink` | at least one | none |

### Ports

Each port is `{"name": ..., "type": ...}`.

- **`name`**: lowercase letters, digits and underscores, starting with a letter. Wires in a pipeline refer to a port as `<node>.<port>`, for example `motion1.video`. A name must be unique among a plugin's inputs, and among its outputs; an input and an output may share a name, as `video` does above.
- **`type`**: what the port carries. Milestone 1 has one type, `video`. Event types, such as detection results, arrive in Milestone 3.

A wire can only connect two ports of the same type.

### Settings: `config`

`config` is a [JSON Schema](https://json-schema.org) (draft 2020-12) that describes an object: one property per setting. It must have `"type": "object"`, and it must be self-contained: a `$ref` may only point inside it, for example to its own `#/$defs/...`.

- A node in a pipeline gives its settings as a JSON object, and the CLI checks it against this schema before starting anything.
- A setting the node leaves out takes its `default` from the schema. Give every setting a default unless the user must choose it, and list the ones without a default in `required`.
- Use the schema's own keywords to say what is allowed, such as `minimum`, `maximum` and `enum`, so mistakes are caught before a plugin starts.
- Add `"additionalProperties": false` so a misspelt setting in a node is caught rather than ignored.

## Checking a manifest

The formal definition is [`spec/manifest.schema.json`](../spec/manifest.schema.json). It checks every rule about a single manifest except the few that JSON Schema can't express. The CLI checks those when it loads plugins:

- port names are unique among a plugin's inputs, and among its outputs;
- plugin names are unique across the plugins folder;
- every `default` in `config` is valid for its own setting, and every `$ref` in it resolves;
- no name ends in a newline: the schema's patterns can't rule this out when checked in Python, where `$` also matches before a final newline.

Whether a wire connects ports of the same type is a rule about pipelines; see [graph-format.md](graph-format.md).

## The environment

When `opencctv deploy` starts a node, it starts the plugin's container with these environment variables. They are everything the plugin needs to know; a plugin never reads the pipeline file.

| Variable | Holds | Example |
|---|---|---|
| `OPENCCTV_NODE` | the node's id | `motion1` |
| `OPENCCTV_CONFIG` | the node's settings, as a JSON object | `{"min_area": 500, "history": 500}` |
| `OPENCCTV_IN_<PORT>` | the stream URL of input port `<port>` | `OPENCCTV_IN_VIDEO=rtsp://mediamtx:8554/demo/cam1/video` |
| `OPENCCTV_OUT_<PORT>` | the stream URL of output port `<port>` | `OPENCCTV_OUT_VIDEO=rtsp://mediamtx:8554/demo/motion1/video` |

- **`<PORT>`** is the port's name from `plugin.json` in upper case: port `video` gives `OPENCCTV_IN_VIDEO`, port `left_eye` gives `OPENCCTV_IN_LEFT_EYE`. This is why port names use `_` and not `-`.
- **Stream URLs** are always `rtsp://mediamtx:8554/<graph>/<node>/<port>`. An output's URL names its own node and port; an input's URL is the URL of the output wired to it. In the example, `motion1` reads `cam1`'s output.
- **`OPENCCTV_CONFIG` is complete.** The CLI has already filled in every default from the plugin's `config` schema, so a plugin never applies defaults itself. A plugin with no settings gets `{}`.

A plugin built on the C++ SDK doesn't read these variables itself: `opencctv::Node` does, and stops the plugin with exit code 2 and a clear message if one is missing or malformed. The same goes for a setting the plugin reads with `node.setting<int>("min_area")` that is missing or of the wrong type. See [`sdk/cpp`](../sdk/cpp/README.md).

## Files

A plugin that saves files, such as the snapshot sink, saves them under `/data`. For every sink, `opencctv deploy` creates the folder `./data/<graph>/` in the folder it runs in, mounts it at `/data`, and starts the container as the user who ran `opencctv deploy`, so that user owns the files and can open and delete them. Give a plugin's image an unprivileged default user (`USER nobody`); the CLI's `--user` replaces it.

## Stopping

`opencctv stop` stops a plugin's container, which sends the plugin SIGTERM. The plugin should then finish what it's doing and exit with code 0. Docker kills it if it's still running 10 seconds later.

With the C++ SDK, SIGTERM makes `Input::read()` return nothing, so a plugin that reads video leaves its loop by itself. A source plugin, which has no input, checks `opencctv::stop_requested()` in its loop instead.

The signal only reaches the plugin if the plugin is the container's main process. Write the image's `ENTRYPOINT` in exec form, `ENTRYPOINT ["/usr/local/bin/my-plugin"]`, not shell form, `ENTRYPOINT /usr/local/bin/my-plugin`: in shell form a shell may be the main process, and it doesn't pass SIGTERM on, and Docker kills the plugin after 10 seconds.
