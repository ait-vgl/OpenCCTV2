# Plugin contract

A plugin is a container image plus a manifest. This page describes the manifest. How a running plugin receives its inputs, outputs and configuration is added here with the C++ SDK; [architecture.md](architecture.md#plugins) gives the outline.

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
      "history":  {"type": "integer", "minimum": 1, "default": 500}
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
