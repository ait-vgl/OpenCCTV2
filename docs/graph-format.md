# Graph format

A pipeline is a graph, saved as a JSON file. It says which plugins run, with which settings, and how their ports are connected. This project uses "pipeline" and "graph" for the same thing.

## Example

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

## Fields

| Field | Required | What it holds |
|---|---|---|
| `name` | yes | The pipeline's name. Lowercase letters, digits and hyphens, starting with a letter: `demo`, `lobby-2`. It names everything the pipeline creates: its streams, its containers and its data folder `./data/<graph>/`, and `opencctv stop <graph>` uses it. Two pipelines running at once need different names. |
| `nodes` | yes | The nodes, at least one. |
| `wires` | no | The connections. Leave it out, or give `[]`, for a pipeline with none. |

No other fields are allowed, so a misspelt field name is caught rather than silently ignored.

### Nodes

A node is one running instance of a plugin. Two nodes can run the same plugin with different settings.

| Field | Required | What it holds |
|---|---|---|
| `id` | yes | The node's id, unique in the pipeline. Same characters as `name`: `cam1`, `motion-fast`. |
| `plugin` | yes | The `name` of the plugin to run, from its [`plugin.json`](plugin-contract.md). |
| `config` | no | The node's settings, as a JSON object. Settings left out take the plugin's defaults. If the plugin has no settings, leave it out or give `{}`. |

### Wires

A wire connects an output port of one node to an input port of another. Both ends are written `<node>.<port>`:

```json
{"from": "cam1.video", "to": "motion1.video"}
```

Each output port becomes one stream, named `<graph>/<node>/<port>`, for example `demo/motion1/video`. That is why names and ids may not contain `/` or `.`. Port names use `_` rather than `-` because each port also becomes an environment variable, such as `OPENCCTV_IN_VIDEO`, for the plugin.

## Rules beyond the schema

[`spec/graph.schema.json`](../spec/graph.schema.json) checks the shape of the file. A graph also has to make sense with the plugins it uses, which no schema of one file can check. The `opencctv` CLI checks these rules, with `opencctv validate` and again before `opencctv deploy` starts anything:

1. **Node ids are unique** in the pipeline.
2. **Every plugin exists**: each node's `plugin` names a plugin the CLI can find.
3. **Every config is valid**: each node's `config` passes its plugin's config schema, after defaults are filled in. A plugin with no config schema takes no settings, so its nodes may only give `{}`.
4. **Wire ends exist and point the right way**: `from` is an output port of its node, and `to` is an input port of its node.
5. **Every input has exactly one wire.** An input with no wire would wait forever, and one with two would have to pick.
6. **An output can feed any number of inputs, or none.** One stream can be read many times.
7. **Port types match** at both ends of a wire. In Milestone 1 every port is `video`, so this always holds for now.
8. **There are no cycles**: following wires from any node never leads back to it.
9. **No name, id, plugin or wire end ends in a newline.** The schema's patterns can't rule this out when checked in Python, where `$` also matches before a final newline.

A graph that breaks any rule is rejected as a whole, with every problem listed, and nothing starts.
