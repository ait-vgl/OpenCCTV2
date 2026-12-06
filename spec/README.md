# spec

The JSON Schemas that define OpenCCTV 2's file formats. Everything else (the SDK, the CLI, plugins) follows these files.

| Schema | Describes | In plain words |
|---|---|---|
| [`manifest.schema.json`](manifest.schema.json) | A plugin's `plugin.json` | [docs/plugin-contract.md](../docs/plugin-contract.md) |

## Layout

```
spec/
├── manifest.schema.json
├── examples/manifest/
│   ├── valid/       manifests the schema accepts
│   └── invalid/     manifests it rejects, one mistake each
└── tests/           checks every example against its schema
```

## Test

Needs [uv](https://docs.astral.sh/uv/).

```bash
cd spec
uv run pytest              # check every example
uv run ruff check          # lint the tests
uv run ruff format --check # check formatting (drop --check to fix it)
```

CI runs the same three commands on every pull request and every push to `main` ([`.github/workflows/ci.yml`](../.github/workflows/ci.yml)).

Each invalid example must fail for its own reason: `tests/test_manifest_schema.py` lists the error every file is expected to produce. To add a case, add a JSON file under `examples/` and, for an invalid one, its expected error in that list.
