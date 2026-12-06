"""Checks spec/graph.schema.json against the example graphs in spec/examples/graph/."""

import pytest

from schema_examples import check_one_error, example_names, load_example, validator

# Each invalid example has exactly one mistake, and must produce exactly this error:
# (where in the graph, which schema rule, a word the error message must contain).
EXPECTED_ERRORS = {
    "not-an-object.json": ("$", "type", "object"),
    "unknown-field.json": ("$", "additionalProperties", "wire"),
    "missing-name.json": ("$", "required", "name"),
    "name-not-string.json": ("$.name", "type", "string"),
    "name-uppercase.json": ("$.name", "pattern", "Demo"),
    "name-with-slash.json": ("$.name", "pattern", "site/demo"),
    "missing-nodes.json": ("$", "required", "nodes"),
    "nodes-not-array.json": ("$.nodes", "type", "array"),
    "empty-nodes.json": ("$.nodes", "minItems", "non-empty"),
    "node-not-object.json": ("$.nodes[0]", "type", "object"),
    "node-unknown-field.json": ("$.nodes[1]", "additionalProperties", "settings"),
    "node-without-id.json": ("$.nodes[0]", "required", "id"),
    "node-id-starts-with-digit.json": ("$.nodes[0].id", "pattern", "1cam"),
    "node-id-with-underscore.json": ("$.nodes[0].id", "pattern", "cam_1"),
    "node-id-with-dot.json": ("$.nodes[0].id", "pattern", "cam.1"),
    "node-without-plugin.json": ("$.nodes[0]", "required", "plugin"),
    "node-plugin-uppercase.json": ("$.nodes[1].plugin", "pattern", "Motion"),
    "node-config-not-object.json": ("$.nodes[1].config", "type", "object"),
    "wires-not-array.json": ("$.wires", "type", "array"),
    "wire-not-object.json": ("$.wires[0]", "type", "object"),
    "wire-unknown-field.json": ("$.wires[0]", "additionalProperties", "type"),
    "wire-without-from.json": ("$.wires[0]", "required", "from"),
    "wire-without-to.json": ("$.wires[0]", "required", "to"),
    "wire-from-without-port.json": ("$.wires[0].from", "pattern", "cam1"),
    "wire-to-without-port.json": ("$.wires[0].to", "pattern", "motion1"),
    "wire-end-not-string.json": ("$.wires[0].from", "type", "string"),
    "wire-end-extra-part.json": ("$.wires[0].to", "pattern", "video.left"),
    "wire-end-node-uppercase.json": ("$.wires[0].from", "pattern", "Cam1"),
    "wire-end-port-with-hyphen.json": ("$.wires[0].from", "pattern", "video-out"),
}

graph = validator("graph")


def test_schema_is_a_valid_json_schema():
    graph.check_schema(graph.schema)


@pytest.mark.parametrize("name", example_names("graph", "valid"))
def test_valid_example_passes(name):
    errors = [e.message for e in graph.iter_errors(load_example("graph", "valid", name))]
    assert errors == []


def test_every_invalid_example_has_an_expected_error():
    assert example_names("graph", "invalid") == sorted(EXPECTED_ERRORS)


@pytest.mark.parametrize("name", sorted(EXPECTED_ERRORS))
def test_invalid_example_fails_for_its_reason(name):
    errors = list(graph.iter_errors(load_example("graph", "invalid", name)))
    check_one_error(errors, *EXPECTED_ERRORS[name])
