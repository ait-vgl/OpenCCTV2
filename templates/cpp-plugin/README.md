<!-- Made from templates/cpp-plugin: see templates/README.md for how. -->

# my-plugin

An analytic that passes video through and writes its node's name in a corner of the picture.

## Ports

| Port | Direction | Type |
|---|---|---|
| `video` | input | `video` |
| `video` | output | `video` |

## Settings

| Setting | Default | Allowed | What it does |
|---|---|---|---|
| `corner` | `"top-left"` | `"top-left"`, `"top-right"`, `"bottom-left"`, `"bottom-right"` | Where to write the node's name. |

## Build

Build the SDK image once, from the repository root:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

Then build the plugin, from this folder:

```bash
docker build -t opencctv/my-plugin:0.1.0 .
```
