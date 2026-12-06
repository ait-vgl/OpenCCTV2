"""Helpers shared by the schema tests: load a schema and its example files."""

import json
from pathlib import Path
from typing import Any

from jsonschema import Draft202012Validator

SPEC = Path(__file__).resolve().parent.parent


def validator(schema: str) -> Draft202012Validator:
    """A validator for spec/<schema>.schema.json."""
    return Draft202012Validator(json.loads((SPEC / f"{schema}.schema.json").read_text()))


def example_names(schema: str, kind: str) -> list[str]:
    """File names in spec/examples/<schema>/<kind>/, where kind is "valid" or "invalid"."""
    return sorted(p.name for p in (SPEC / "examples" / schema / kind).glob("*.json"))


def load_example(schema: str, kind: str, name: str) -> Any:
    """The parsed JSON of one example file."""
    return json.loads((SPEC / "examples" / schema / kind / name).read_text())


def check_one_error(errors: list, where: str, rule: str, word: str) -> None:
    """Assert there is exactly one error, at `where`, from `rule`, with `word` in its message."""
    assert [(e.json_path, e.validator) for e in errors] == [(where, rule)]
    assert word in errors[0].message
