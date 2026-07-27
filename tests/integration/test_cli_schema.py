#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import pathlib
import struct
import subprocess
import tempfile

import jsonschema


def fixture(path: pathlib.Path) -> None:
    pixels = b"\x00\xff\xff\x00"
    header = b"AIBCGRY1" + struct.pack("<IIIIIIQ", 1, 40, 1, 2, 2, 2, len(pixels))
    path.write_bytes(header + pixels)


def invoke(command: list[str]) -> tuple[dict, int]:
    result = subprocess.run(command, check=False, capture_output=True)
    assert result.stderr == b"", result.stderr
    assert result.stdout.endswith(b"\n")
    assert result.stdout.count(b"\n") == 1
    assert b"\r" not in result.stdout
    return json.loads(result.stdout), result.returncode


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", required=True)
    parser.add_argument("--plugin", required=True)
    parser.add_argument("--schema-root", required=True, type=pathlib.Path)
    args = parser.parse_args()
    cli = str(pathlib.Path(args.cli).resolve(strict=True))
    plugin = str(pathlib.Path(args.plugin).resolve(strict=True))
    schema_root = args.schema_root.resolve(strict=True)

    capabilities_schema = json.loads(
        (schema_root / "capabilities.v1.1.schema.json").read_text(encoding="utf-8")
    )
    decode_schema = json.loads(
        (schema_root / "decode-result.v1.1.schema.json").read_text(encoding="utf-8")
    )
    self_test_schema = json.loads(
        (schema_root / "self-test.v1.schema.json").read_text(encoding="utf-8")
    )
    capabilities_validator = jsonschema.Draft202012Validator(capabilities_schema)
    decode_validator = jsonschema.Draft202012Validator(decode_schema)
    self_test_validator = jsonschema.Draft202012Validator(self_test_schema)

    capabilities, code = invoke([cli, "capabilities", "--json", "--plugin", plugin])
    assert code == 0, capabilities
    capabilities_validator.validate(capabilities)
    assert len(capabilities["plugins"]) == 1
    assert capabilities["feature_flags"]["roi"] is True
    assert capabilities["feature_flags"]["orientation"] is True
    assert capabilities["feature_flags"]["basic_trace"] is True

    self_test, code = invoke([cli, "self-test", "--json", "--plugin", plugin])
    assert code == 0, self_test
    self_test_validator.validate(self_test)

    with tempfile.TemporaryDirectory() as temporary:
        path = pathlib.Path(temporary) / "sample.aibcgray8"
        fixture(path)
        path = path.resolve(strict=True)
        decoded, code = invoke(
            [cli, "decode", "--input", str(path), "--json", "--plugin", plugin]
        )
        assert code == 0, decoded
        decode_validator.validate(decoded)
        assert decoded["status"] == "no_symbol" and decoded["symbols"] == []
        assert decoded["trace"] == []

        traced, traced_code = invoke(
            [
                cli,
                "decode",
                "--input",
                str(path),
                "--roi",
                "1,0,1,2",
                "--orientation",
                "90",
                "--trace",
                "basic",
                "--json",
                "--plugin",
                plugin,
            ]
        )
        assert traced_code == 0
        decode_validator.validate(traced)
        assert traced["status"] == "no_symbol"
        assert [event["stage"] for event in traced["trace"]] == [1, 2, 3, 4, 5]
        assert all(event["flags"] == 0 for event in traced["trace"])

        out_of_bounds, out_of_bounds_code = invoke(
            [
                cli,
                "decode",
                "--input",
                str(path),
                "--roi",
                "1,1,2,2",
                "--json",
            ]
        )
        decode_validator.validate(out_of_bounds)
        assert out_of_bounds_code == 2
        assert out_of_bounds["status"] == "invalid_request"
        assert out_of_bounds["trace"] == []

        missing, code_missing = invoke(
            [cli, "decode", "--input", str(path) + ".missing", "--json"]
        )
        malformed_path = pathlib.Path(temporary) / "malformed.aibcgray8"
        malformed_path.write_bytes(b"not-a-fixture")
        malformed_path = malformed_path.resolve(strict=True)
        malformed, code_malformed = invoke(
            [cli, "decode", "--input", str(malformed_path), "--json"]
        )
        unavailable_plugin = pathlib.Path(temporary) / "missing-plugin.dll"
        plugin_failure, code_plugin = invoke(
            [
                cli,
                "decode",
                "--input",
                str(path),
                "--json",
                "--plugin",
                str(unavailable_plugin),
            ]
        )
        capabilities_failure, code_capabilities_failure = invoke(
            [cli, "capabilities", "--json", "--plugin", str(unavailable_plugin)]
        )
        self_test_failure, code_self_test_failure = invoke(
            [cli, "self-test", "--json", "--plugin", str(unavailable_plugin)]
        )

        invalid_decode_commands = [
            [cli, "decode", "--json"],
            [cli, "decode", "--input", str(path), "--roi", "0,0,1", "--json"],
            [cli, "decode", "--input", str(path), "--roi", "0,0,0,1", "--json"],
            [cli, "decode", "--input", str(path), "--roi", "-1,0,1,1", "--json"],
            [cli, "decode", "--input", str(path), "--roi", "0,0,4294967296,1", "--json"],
            [cli, "decode", "--input", str(path), "--orientation", "45", "--json"],
            [cli, "decode", "--input", str(path), "--orientation", "+90", "--json"],
            [cli, "decode", "--input", str(path), "--trace", "full", "--json"],
            [
                cli,
                "decode",
                "--input",
                str(path),
                "--trace",
                "none",
                "--trace",
                "basic",
                "--json",
            ],
            [cli, "decode", "--input", str(path), "--roi", "--json"],
        ]
        for command in invalid_decode_commands:
            value, invalid_code = invoke(command)
            decode_validator.validate(value)
            assert invalid_code == 2 and value["status"] == "invalid_request"
            assert value["trace"] == []

    for value in (missing, malformed, plugin_failure):
        decode_validator.validate(value)
        assert value["trace"] == []
    assert code_missing == 3 and missing["status"] == "source_unavailable"
    assert code_malformed == 3 and malformed["status"] == "limit_exceeded"
    assert code_plugin == 4 and plugin_failure["status"] == "plugin_unavailable"

    capabilities_validator.validate(capabilities_failure)
    assert code_capabilities_failure == 4
    assert capabilities_failure["status"] == "plugin_unavailable"
    invalid_capabilities, invalid_capabilities_code = invoke(
        [cli, "capabilities", "--roi", "0,0,1,1", "--json"]
    )
    capabilities_validator.validate(invalid_capabilities)
    assert invalid_capabilities_code == 2
    assert invalid_capabilities["status"] == "invalid_request"

    self_test_validator.validate(self_test_failure)
    assert code_self_test_failure == 4
    assert self_test_failure["status"] == "plugin_unavailable"
    invalid_self_test, invalid_self_test_code = invoke(
        [cli, "self-test", "--trace", "basic", "--json"]
    )
    self_test_validator.validate(invalid_self_test)
    assert invalid_self_test_code == 2
    assert invalid_self_test["status"] == "invalid_request"
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
