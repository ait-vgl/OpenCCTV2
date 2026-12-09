"""Checks the plugin.json of every plugin in plugins/, and every template in templates/,
against spec/manifest.schema.json."""

import json

import pytest
from jsonschema import Draft202012Validator

from schema_examples import SPEC, validator

ROOT = SPEC.parent
PLUGINS = ROOT / "plugins"
MANIFESTS = sorted(PLUGINS.glob("*/*/plugin.json"))  # plugins/<kind>/<name>/plugin.json
TEMPLATES = sorted((ROOT / "templates").glob("*/plugin.json"))  # templates/<template>/plugin.json

manifest = validator("manifest")


def test_there_are_plugins():
    assert MANIFESTS, f"no plugin.json found under {PLUGINS}"


@pytest.mark.parametrize("path", MANIFESTS, ids=lambda p: str(p.relative_to(ROOT)))
def test_manifest_is_valid(path):
    plugin = json.loads(path.read_text())
    assert list(manifest.iter_errors(plugin)) == []
    # The folder layout matches the manifest: plugins/<kind>/<name>/.
    assert path.parent.name == plugin["name"]
    assert path.parent.parent.name == plugin["kind"]


def test_there_are_templates():
    assert TEMPLATES, f"no plugin.json found under {ROOT / 'templates'}"


@pytest.mark.parametrize("path", TEMPLATES, ids=lambda p: str(p.relative_to(ROOT)))
def test_template_manifest_is_valid(path):
    assert list(manifest.iter_errors(json.loads(path.read_text()))) == []


@pytest.mark.parametrize("path", MANIFESTS + TEMPLATES, ids=lambda p: str(p.relative_to(ROOT)))
def test_defaults_are_valid_settings(path):
    config = json.loads(path.read_text()).get("config", {})
    for name, setting in config.get("properties", {}).items():
        if "default" in setting:
            # Checked as {name: default}, with the config's $defs, so a $ref in the setting works.
            schema = {"properties": {name: setting}, "$defs": config.get("$defs", {})}
            errors = list(Draft202012Validator(schema).iter_errors({name: setting["default"]}))
            assert errors == [], f"the default of {name} breaks its own schema"
