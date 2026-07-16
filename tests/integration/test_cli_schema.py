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
    schemas = {
        name: json.loads((args.schema_root / f"{name}.v1.schema.json").read_text(encoding="utf-8"))
        for name in ("capabilities", "decode-result", "self-test")
    }
    capabilities, code = invoke([args.cli, "capabilities", "--json", "--plugin", args.plugin])
    assert code == 0
    jsonschema.Draft202012Validator(schemas["capabilities"]).validate(capabilities)
    assert len(capabilities["plugins"]) == 1
    self_test, code = invoke([args.cli, "self-test", "--json", "--plugin", args.plugin])
    assert code == 0
    jsonschema.Draft202012Validator(schemas["self-test"]).validate(self_test)
    with tempfile.TemporaryDirectory() as temporary:
        path = pathlib.Path(temporary) / "sample.aibcgray8"
        fixture(path)
        decoded, code = invoke(
            [args.cli, "decode", "--input", str(path), "--json", "--plugin", args.plugin]
        )
        missing, code_missing = invoke(
            [args.cli, "decode", "--input", str(path) + ".missing", "--json"]
        )
        malformed_path = pathlib.Path(temporary) / "malformed.aibcgray8"
        malformed_path.write_bytes(b"not-a-fixture")
        malformed, code_malformed = invoke(
            [args.cli, "decode", "--input", str(malformed_path), "--json"]
        )
        unavailable_plugin = pathlib.Path(temporary) / "missing-plugin.dll"
        plugin_failure, code_plugin = invoke(
            [
                args.cli,
                "decode",
                "--input",
                str(path),
                "--json",
                "--plugin",
                str(unavailable_plugin),
            ]
        )
        capabilities_failure, code_capabilities_failure = invoke(
            [args.cli, "capabilities", "--json", "--plugin", str(unavailable_plugin)]
        )
        self_test_failure, code_self_test_failure = invoke(
            [args.cli, "self-test", "--json", "--plugin", str(unavailable_plugin)]
        )
    assert code == 0
    jsonschema.Draft202012Validator(schemas["decode-result"]).validate(decoded)
    assert decoded["status"] == "no_symbol" and decoded["symbols"] == []
    for value in (missing, malformed, plugin_failure):
        jsonschema.Draft202012Validator(schemas["decode-result"]).validate(value)
    assert code_missing == 3 and missing["status"] == "source_unavailable"
    assert code_malformed == 3 and malformed["status"] == "limit_exceeded"
    assert code_plugin == 4 and plugin_failure["status"] == "plugin_unavailable"
    usage, usage_code = invoke([args.cli, "decode", "--json"])
    jsonschema.Draft202012Validator(schemas["decode-result"]).validate(usage)
    assert usage_code == 2 and usage["status"] == "invalid_request"
    jsonschema.Draft202012Validator(schemas["capabilities"]).validate(capabilities_failure)
    assert code_capabilities_failure == 4
    assert capabilities_failure["status"] == "plugin_unavailable"
    jsonschema.Draft202012Validator(schemas["self-test"]).validate(self_test_failure)
    assert code_self_test_failure == 4
    assert self_test_failure["status"] == "plugin_unavailable"
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
