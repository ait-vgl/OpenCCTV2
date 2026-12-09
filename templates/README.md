# templates

Starting points for new plugins.

| Template | What it is |
|---|---|
| [`cpp-plugin`](cpp-plugin) | A C++ plugin on the [C++ SDK](../sdk/cpp/README.md) and OpenCV. As it stands, it is a working analytic, `my-plugin`, that passes video through and writes its node's name in a corner. |

## Making a C++ plugin

Four steps, from the repository root. The examples make an analytic called `label`.

### 1. Copy

Plugins live in `plugins/<kind>/<name>/`, where `<kind>` is `source`, `analytic` or `sink`. The folder must not exist yet, or `cp` puts the copy inside it:

```bash
cp -r templates/cpp-plugin plugins/analytic/label
```

### 2. Rename

The name `my-plugin` appears in the copy's `plugin.json`, `main.cpp`, `CMakeLists.txt`, `Dockerfile` and `README.md`. Replace it everywhere:

```bash
grep -rl my-plugin plugins/analytic/label | xargs sed -i 's/my-plugin/label/g'
```

On macOS, write `sed -i ''` instead of `sed -i`. A name is lowercase letters, digits and hyphens, starting with a letter.

### 3. Edit

- **`plugin.json`** says what the plugin is: its `kind`, its ports and its settings. [docs/plugin-contract.md](../docs/plugin-contract.md) explains each field. Set `kind` to match the folder you copied into.
  - Describe each setting in `config`, with a `default` unless the user must choose it. The CLI fills in defaults and checks settings before the plugin starts, so the plugin can read them without checking.
- **`main.cpp`** is the plugin. Replace the work inside the loop with yours. The template is an analytic; for another kind:
  - A **source** has `outputs` only: delete `inputs` from `plugin.json`. In `main.cpp`, drop the `Input`, loop `while (!opencctv::stop_requested())`, make each frame yourself and pace the writes, as the [C++ SDK's README](../sdk/cpp/README.md) and [test-pattern](../plugins/source/test-pattern) show.
  - A **sink** has `inputs` only: delete `outputs`. In `main.cpp`, drop the `Output`. A sink that saves files saves them under `/data` (the contract's ["Files"](../docs/plugin-contract.md#files)), as [snapshot](../plugins/sink/snapshot) does.

  The plugins in [`plugins/`](../plugins) are fuller examples, one of each kind: [test-pattern](../plugins/source/test-pattern), [motion](../plugins/analytic/motion) and [snapshot](../plugins/sink/snapshot).
- **`README.md`** is the plugin's own: say what it does, and keep its ports and settings tables in step with `plugin.json`.
- **`CMakeLists.txt` and `Dockerfile`**: if you use more OpenCV modules than `core` and `imgproc`, add them to `find_package(OpenCV ...)` and their runtime packages to the `Dockerfile`, such as `libopencv-video410` for `video`. See the SDK README's "Using it from a plugin".

### 4. Build

Build the SDK image once, then the plugin, tagged with the `image` from its `plugin.json`:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

```bash
docker build -t opencctv/label:0.1.0 plugins/analytic/label
```

To try it before `opencctv deploy` ([#13](https://github.com/ait-vgl/OpenCCTV2/issues/13)) arrives, run it by hand with the environment the CLI would give it, as [motion's README](../plugins/analytic/motion/README.md#run-it-by-hand) shows.

CI follows these four steps on every pull request, and runs the result, so the template always works with the current SDK.
