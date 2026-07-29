#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import pathlib
import subprocess
import sys
from typing import Any


def unique_object(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key: {key}")
        result[key] = value
    return result


def load_json(path: pathlib.Path) -> dict[str, Any]:
    with path.open("r", encoding="utf-8") as stream:
        value = json.load(stream, object_pairs_hook=unique_object)
    if not isinstance(value, dict):
        raise ValueError(f"{path} must contain a JSON object")
    return value


def read_allowlist(path: pathlib.Path) -> list[str]:
    return [
        line.strip()
        for line in path.read_text(encoding="utf-8").splitlines()
        if line.strip() and not line.lstrip().startswith("#")
    ]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--probe", required=True, type=pathlib.Path)
    parser.add_argument("--manifest", required=True, type=pathlib.Path)
    parser.add_argument("--m0-manifest", required=True, type=pathlib.Path)
    parser.add_argument("--profile", required=True)
    parser.add_argument("--sdk-allow", required=True, type=pathlib.Path)
    parser.add_argument("--plugin-allow", required=True, type=pathlib.Path)
    args = parser.parse_args()

    manifest = load_json(args.manifest)
    m0_manifest = load_json(args.m0_manifest)
    if manifest.get("schema_version") != 1:
        raise ValueError("invalid M1 image ABI manifest schema")
    if manifest.get("base_checkpoint") != "883a1cd4d292fb55032167d28ea20b24db30607a":
        raise ValueError("M1 image ABI base checkpoint changed")

    sdk_exports = read_allowlist(args.sdk_allow)
    plugin_exports = read_allowlist(args.plugin_allow)
    if len(sdk_exports) != manifest.get("sdk_export_count") or len(set(sdk_exports)) != 20:
        raise ValueError("SDK must expose exactly 20 unique exports")
    m0_exports = m0_manifest.get("sdk_exports")
    if not isinstance(m0_exports, list) or any(name not in sdk_exports for name in m0_exports):
        raise ValueError("SDK no longer contains every frozen M0 export")
    added_exports = [name for name in sdk_exports if name not in m0_exports]
    if added_exports != manifest.get("sdk_exports_added"):
        raise ValueError("SDK export delta must contain only the two trace accessors")
    if plugin_exports != manifest.get("plugin_exports") or plugin_exports != m0_manifest.get(
        "plugin_exports"
    ):
        raise ValueError("plugin export set differs from the frozen M0 manifest")

    profiles = manifest.get("platforms")
    if not isinstance(profiles, dict) or set(profiles) != {
        "windows-msvc",
        "windows-mingw",
        "linux",
    }:
        raise ValueError("manifest must keep separate MSVC, MinGW, and Linux facts")
    if args.profile not in profiles:
        raise ValueError(f"unknown ABI profile: {args.profile}")

    completed = subprocess.run(
        [str(args.probe)],
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="strict",
        timeout=15,
    )
    if completed.returncode != 0 or completed.stderr:
        raise ValueError(
            f"ABI probe failed: exit={completed.returncode} stderr={completed.stderr.strip()}"
        )
    actual = json.loads(completed.stdout, object_pairs_hook=unique_object)
    profile = profiles[args.profile]
    m0_profiles = m0_manifest.get("platforms")
    if not isinstance(m0_profiles, dict) or args.profile not in m0_profiles:
        raise ValueError(f"M0 manifest lacks ABI profile: {args.profile}")
    m0_profile = m0_profiles[args.profile]
    m0_scan_options = m0_profile["layouts"]["aibc_v1_scan_options"]
    m1_scan_options = profile["layouts"]["aibc_v1_scan_options"]
    if m1_scan_options["alignof"] != m0_scan_options["alignof"]:
        raise ValueError("M1 changed frozen M0 scan-options alignment")
    if m1_scan_options["sizeof"] < m0_scan_options["sizeof"]:
        raise ValueError("M1 scan-options layout is shorter than the frozen M0 prefix")
    for field, offset in m0_scan_options["offsetof"].items():
        if m1_scan_options["offsetof"].get(field) != offset:
            raise ValueError(f"M1 changed frozen M0 scan-options field offset: {field}")
    expected_constants = dict(m0_manifest["constants"])
    for name, value in manifest["constants"].items():
        if name in expected_constants and expected_constants[name] != value:
            raise ValueError(f"M1 changed frozen M0 constant: {name}")
        expected_constants[name] = value
    expected_layouts = dict(m0_profile["layouts"])
    expected_layouts.update(profile["layouts"])
    expected = {
        "calling_convention": profile["calling_convention"],
        "data_model": profile["data_model"],
        "pointer_size": profile["pointer_size"],
        "size_t_size": profile["size_t_size"],
        "long_size": profile["long_size"],
        "constants": expected_constants,
        "layouts": expected_layouts,
    }
    if actual != expected:
        raise ValueError(f"ABI facts differ for {args.profile}\nactual={actual!r}\nexpected={expected!r}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, json.JSONDecodeError, subprocess.SubprocessError) as error:
        print(f"M1 image ABI manifest validation failed: {error}", file=sys.stderr)
        raise SystemExit(1)
