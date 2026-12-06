"""Checks spec/manifest.schema.json against the example manifests in spec/examples/manifest/."""

import pytest

from schema_examples import check_one_error, example_names, load_example, validator

# Each invalid example has exactly one mistake, and must produce exactly this error:
# (where in the manifest, which schema rule, a word the error message must contain).
EXPECTED_ERRORS = {
    "not-an-object.json": ("$", "type", "object"),
    "missing-name.json": ("$", "required", "name"),
    "missing-version.json": ("$", "required", "version"),
    # No ports either: with ports, a kind rule that wrongly applied without a kind could go unseen.
    "missing-kind.json": ("$", "required", "kind"),
    "missing-image.json": ("$", "required", "image"),
    "name-not-string.json": ("$.name", "type", "string"),
    "version-not-string.json": ("$.version", "type", "string"),
    "image-not-string.json": ("$.image", "type", "string"),
    "inputs-not-array.json": ("$.inputs", "type", "array"),
    "outputs-not-array.json": ("$.outputs", "type", "array"),
    "name-uppercase.json": ("$.name", "pattern", "Motion"),
    "version-two-parts.json": ("$.version", "pattern", "1.0"),
    "version-leading-zero.json": ("$.version", "pattern", "01.0.0"),
    "version-prerelease-leading-zero.json": ("$.version", "pattern", "1.0.0-01"),
    "version-empty-prerelease-part.json": ("$.version", "pattern", "a..b"),
    "kind-unknown.json": ("$.kind", "enum", "filter"),
    "image-has-space.json": ("$.image", "pattern", "motion 0.1.0"),
    "unknown-field.json": ("$", "additionalProperties", "ouputs"),
    "port-type-unknown.json": ("$.outputs[0].type", "enum", "events"),
    "port-name-uppercase.json": ("$.inputs[0].name", "pattern", "Video"),
    "port-name-has-hyphen.json": ("$.inputs[0].name", "pattern", "video-in"),
    "port-not-object.json": ("$.inputs[0]", "type", "object"),
    "port-without-name.json": ("$.inputs[0]", "required", "name"),
    "port-name-not-string.json": ("$.inputs[0].name", "type", "string"),
    "port-without-type.json": ("$.inputs[0]", "required", "type"),
    "port-unknown-field.json": ("$.inputs[0]", "additionalProperties", "codec"),
    "source-with-input.json": ("$.inputs", "maxItems", "empty"),
    "source-without-output.json": ("$", "required", "outputs"),
    "source-empty-outputs.json": ("$.outputs", "minItems", "non-empty"),
    "analytic-without-input.json": ("$", "required", "inputs"),
    "analytic-empty-inputs.json": ("$.inputs", "minItems", "non-empty"),
    "analytic-without-output.json": ("$", "required", "outputs"),
    "analytic-empty-outputs.json": ("$.outputs", "minItems", "non-empty"),
    "sink-without-input.json": ("$", "required", "inputs"),
    "sink-empty-inputs.json": ("$.inputs", "minItems", "non-empty"),
    "sink-with-output.json": ("$.outputs", "maxItems", "empty"),
    "config-without-type.json": ("$.config", "required", "type"),
    "config-describes-string.json": ("$.config.type", "const", "object"),
    # `true` is a valid JSON Schema (it accepts anything), but config must be a schema object.
    "config-not-object.json": ("$.config", "type", "object"),
    "config-other-draft.json": ("$.config['$schema']", "const", "2020-12"),
    # The draft 2020-12 meta-schema defines "type" as anyOf(a type name, a list of type names).
    "config-broken-schema.json": ("$.config.properties.min_area.type", "anyOf", "5"),
}

manifest = validator("manifest")


def test_schema_is_a_valid_json_schema():
    manifest.check_schema(manifest.schema)


@pytest.mark.parametrize("name", example_names("manifest", "valid"))
def test_valid_example_passes(name):
    errors = [e.message for e in manifest.iter_errors(load_example("manifest", "valid", name))]
    assert errors == []


def test_every_invalid_example_has_an_expected_error():
    assert example_names("manifest", "invalid") == sorted(EXPECTED_ERRORS)


@pytest.mark.parametrize("name", sorted(EXPECTED_ERRORS))
def test_invalid_example_fails_for_its_reason(name):
    errors = list(manifest.iter_errors(load_example("manifest", "invalid", name)))
    check_one_error(errors, *EXPECTED_ERRORS[name])
