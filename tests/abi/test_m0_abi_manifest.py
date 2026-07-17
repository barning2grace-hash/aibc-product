#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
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


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(65536), b""):
            digest.update(block)
    return digest.hexdigest()


def git_blob_id(path: pathlib.Path) -> str:
    data = path.read_bytes()
    digest = hashlib.sha1(usedforsecurity=False)
    digest.update(f"blob {len(data)}\0".encode("ascii"))
    digest.update(data)
    return digest.hexdigest()


def require_equal(label: str, actual: Any, expected: Any) -> None:
    if actual != expected:
        raise ValueError(f"{label} mismatch\nactual:   {actual!r}\nexpected: {expected!r}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--probe", required=True, type=pathlib.Path)
    parser.add_argument("--manifest", required=True, type=pathlib.Path)
    parser.add_argument("--profile", required=True)
    parser.add_argument("--baseline-root", required=True, type=pathlib.Path)
    parser.add_argument("--sdk-allow", required=True, type=pathlib.Path)
    parser.add_argument("--plugin-allow", required=True, type=pathlib.Path)
    args = parser.parse_args()

    manifest = load_json(args.manifest)
    require_equal("schema_version", manifest.get("schema_version"), 1)
    require_equal(
        "baseline_commit",
        manifest.get("baseline_commit"),
        "19cb05625059d25d66cedc210f8b789cb27e4bdc",
    )

    headers = manifest.get("headers")
    if not isinstance(headers, dict) or set(headers) != {
        "aibc.h",
        "aibc.hpp",
        "aibc_plugin.h",
        "aibc_version.h",
    }:
        raise ValueError("manifest headers must contain exactly the four M0 public headers")
    for name, facts in headers.items():
        if not isinstance(facts, dict) or set(facts) != {"git_blob", "sha256"}:
            raise ValueError(f"invalid header facts for {name}")
        header_path = args.baseline_root / "aibc" / name
        require_equal(f"header {name} Git blob", git_blob_id(header_path), facts["git_blob"])
        require_equal(f"header {name} sha256", sha256(header_path), facts["sha256"])

    sdk_exports = manifest.get("sdk_exports")
    plugin_exports = manifest.get("plugin_exports")
    if not isinstance(sdk_exports, list) or len(sdk_exports) != 18:
        raise ValueError("manifest must contain exactly 18 SDK exports")
    if len(set(sdk_exports)) != 18:
        raise ValueError("manifest SDK exports must be unique")
    if not isinstance(plugin_exports, list) or plugin_exports != ["aibc_plugin_query"]:
        raise ValueError("manifest must contain only aibc_plugin_query for the plugin")
    current_sdk_exports = read_allowlist(args.sdk_allow)
    if len(current_sdk_exports) != len(set(current_sdk_exports)):
        raise ValueError("current SDK export allowlist must remain unique")
    missing_m0_exports = [name for name in sdk_exports if name not in current_sdk_exports]
    if missing_m0_exports:
        raise ValueError(f"current SDK is missing frozen M0 exports: {missing_m0_exports!r}")
    require_equal("plugin export allowlist", read_allowlist(args.plugin_allow), plugin_exports)

    completed = subprocess.run(
        [str(args.probe)],
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="strict",
        timeout=15,
    )
    if completed.returncode != 0:
        raise ValueError(
            f"ABI probe exited {completed.returncode}: {completed.stderr.strip()}"
        )
    if completed.stderr:
        raise ValueError("ABI probe must not write stderr on success")
    actual = json.loads(completed.stdout, object_pairs_hook=unique_object)

    profiles = manifest.get("platforms")
    if not isinstance(profiles, dict) or set(profiles) != {
        "linux",
        "windows-mingw",
        "windows-msvc",
    }:
        raise ValueError("manifest must maintain separate Linux, MinGW, and MSVC profiles")
    if args.profile not in profiles:
        raise ValueError(f"unknown ABI profile: {args.profile}")
    profile = profiles[args.profile]
    if not isinstance(profile, dict):
        raise ValueError(f"invalid ABI profile: {args.profile}")

    expected = {
        "calling_convention": profile["calling_convention"],
        "data_model": profile["data_model"],
        "pointer_size": profile["pointer_size"],
        "size_t_size": profile["size_t_size"],
        "long_size": profile["long_size"],
        "constants": manifest["constants"],
        "layouts": profile["layouts"],
    }
    require_equal(f"ABI facts for {args.profile}", actual, expected)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, json.JSONDecodeError, subprocess.SubprocessError) as error:
        print(f"m0 ABI manifest validation failed: {error}", file=sys.stderr)
        raise SystemExit(1)
