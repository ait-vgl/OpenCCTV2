# spec

The JSON Schemas that define OpenCCTV 2's file formats. Everything else (the SDK, the CLI, plugins) follows these files.

| Schema | Describes | In plain words |
|---|---|---|
| [`manifest.schema.json`](manifest.schema.json) | A plugin's `plugin.json` | [docs/plugin-contract.md](../docs/plugin-contract.md) |
| [`graph.schema.json`](graph.schema.json) | A pipeline graph | [docs/graph-format.md](../docs/graph-format.md) |

## Layout

```
spec/
├── manifest.schema.json
├── graph.schema.json
├── examples/
│   ├── manifest/
│   │   ├── valid/      files the schema accepts
│   │   └── invalid/    files it rejects, one mistake each
│   └── graph/          the same, for graphs
└── tests/              checks every example against its schema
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

Each invalid example must fail for its own reason: each schema's test file (`tests/test_<schema>_schema.py`) lists the error every file is expected to produce. To add a case, add a JSON file under `examples/` and, for an invalid one, its expected error in that list.

Invalid examples are named after their one mistake:

- `missing-<field>`: a required top-level field is left out;
- `<thing>-without-<field>`: a required field of a part is left out, such as `node-without-id`;
- `<thing>-empty-<field>`: a list is given as `[]`;
- `<thing>-not-<type>`: a value has the wrong JSON type, such as `nodes-not-array`.
