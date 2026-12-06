"""Checks spec/manifest.schema.json against the example manifests in spec/examples/manifest/."""

import pytest

from schema_examples import check_one_error, example_names, load_example, validator

# Each invalid example has exactly one mistake, and must produce exactly this error:
# (where in the manifest, which schema rule, a word the error message must contain).
EXPECTED_ERRORS = {
    "missing-name.json": ("$", "required", "name"),
    "name-uppercase.json": ("$.name", "pattern", "Motion"),
    "version-not-semver.json": ("$.version", "pattern", "1.0"),
    "version-empty-prerelease-part.json": ("$.version", "pattern", "a..b"),
    "kind-unknown.json": ("$.kind", "enum", "filter"),
    "image-has-space.json": ("$.image", "pattern", "motion 0.1.0"),
    "unknown-field.json": ("$", "additionalProperties", "ouputs"),
    "port-type-unknown.json": ("$.outputs[0].type", "enum", "events"),
    "port-name-invalid.json": ("$.inputs[0].name", "pattern", "Video-In"),
    "port-missing-type.json": ("$.inputs[0]", "required", "type"),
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
    "config-not-object.json": ("$.config.type", "const", "object"),
    "config-other-draft.json": ("$.config['$schema']", "const", "2020-12"),
    # The draft 2020-12 meta-schema defines "type" as anyOf(a type name, a list of type names).
    "config-not-a-schema.json": ("$.config.properties.min_area.type", "anyOf", "5"),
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
