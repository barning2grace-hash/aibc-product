#!/usr/bin/env python3
"""Positive and fail-closed tests for check_plugin_package.py."""

from __future__ import annotations

import argparse
import copy
import hashlib
import importlib.util
import json
import os
import pathlib
import platform
import subprocess
import sys
import tempfile
from typing import Any

import jsonschema


class TestFailure(Exception):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise TestFailure(message)


def load_tool(path: pathlib.Path):
    specification = importlib.util.spec_from_file_location("aibc_check_plugin_package", path)
    require(specification is not None and specification.loader is not None, "tool import failed")
    module = importlib.util.module_from_spec(specification)
    sys.modules[specification.name] = module
    specification.loader.exec_module(module)
    return module


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def host_target() -> tuple[str, str, str]:
    if sys.platform == "win32":
        operating_system = "windows"
        binary_format = "pe"
    elif sys.platform.startswith("linux"):
        operating_system = "linux"
        binary_format = "elf"
    else:
        raise TestFailure(f"unsupported test host: {sys.platform}")

    machine = platform.machine().lower()
    if machine in {"amd64", "x86_64"}:
        architecture = "x86_64"
    elif machine in {"aarch64", "arm64"}:
        architecture = "arm64"
    else:
        raise TestFailure(f"unsupported test architecture: {machine}")
    return operating_system, architecture, binary_format


def base_manifest(
    binary: pathlib.Path,
    *,
    operating_system: str = "linux",
    architecture: str = "x86_64",
    binary_format: str = "elf",
    plugin_id: str = "org.aibc.test",
    symbologies: list[str] | None = None,
) -> dict[str, Any]:
    return {
        "schema_version": "1.0",
        "kind": "aibc-decoder-plugin-package",
        "plugin": {
            "id": plugin_id,
            "version": "1.2.3",
            "build_fingerprint": "test-build-1",
            "abi_version": 65536,
            "entry_symbol": "aibc_plugin_query",
        },
        "binary": {
            "filename": binary.name,
            "size_bytes": binary.stat().st_size,
            "sha256": sha256(binary),
            "os": operating_system,
            "architecture": architecture,
            "format": binary_format,
        },
        "runtime": {
            "thread_model": "reentrant",
            "isolation": "in_process_allowed",
            "max_width": 16384,
            "max_height": 16384,
            "max_payload_bytes": 4096,
            "max_symbols": 16,
            "timeout_ms": 1000,
        },
        "capabilities": {
            "pixel_formats": ["gray8"],
            "symbologies": ["hanxin"] if symbologies is None else symbologies,
            "orientation_metadata": True,
            "raw_bytes_authoritative": True,
            "text_output": "optional_labeled",
            "geometry_fidelity": "corners",
            "validation_metadata": "ecc",
        },
        "provenance": {
            "source_type": "authorized_vendor_sdk",
            "sdk_id": "vendor.hanxin.sdk",
            "sdk_version": "V3.2_2025",
            "sdk_build_fingerprint": "vendor-build-1",
            "license_id": "LicenseRef-Proprietary",
            "redistribution_status": "internal_only",
            "evidence_reference": "docs/hanxin/SDK_CONTRACT_AUDIT.md",
            "sbom_component": "vendor.hanxin.sdk@1.0.0",
        },
    }


def write_manifest(path: pathlib.Path, value: Any) -> None:
    path.write_text(
        json.dumps(value, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )


def invoke(
    tool: pathlib.Path,
    manifest: pathlib.Path,
    binary: pathlib.Path,
    *,
    extra: list[str] | None = None,
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [
            sys.executable,
            "-B",
            os.fspath(tool),
            "--manifest",
            os.fspath(manifest),
            "--binary",
            os.fspath(binary),
            *(extra or []),
        ],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        encoding="utf-8",
        errors="strict",
        timeout=30,
    )


def expect_error(
    tool: pathlib.Path,
    manifest: pathlib.Path,
    binary: pathlib.Path,
    code: str,
    *,
    extra: list[str] | None = None,
) -> None:
    result = invoke(tool, manifest, binary, extra=extra)
    require(result.returncode == 1, f"{code}: wrong exit {result.returncode}")
    require(result.stdout == "", f"{code}: stdout was not empty")
    require(result.stderr == code + "\n", f"{code}: stderr drifted: {result.stderr!r}")


def validate_success(
    result: subprocess.CompletedProcess[str],
    validator: jsonschema.Draft202012Validator,
) -> dict[str, Any]:
    require(result.returncode == 0, f"positive check failed: {result.stderr}")
    require(result.stderr == "", "positive check wrote stderr")
    require(result.stdout.endswith("\n"), "positive result missing newline")
    require(result.stdout.count("\n") == 1, "positive result was not one JSON line")
    value = json.loads(result.stdout)
    validator.validate(value)
    require(value["status"] == "integrity_verified", "status drifted")
    require(value["claims_trust"] == "provided_untrusted", "trust label drifted")
    return value


def mutate_and_expect_schema_error(
    tool: pathlib.Path,
    directory: pathlib.Path,
    binary: pathlib.Path,
    base: dict[str, Any],
    name: str,
    mutation,
) -> None:
    value = copy.deepcopy(base)
    mutation(value)
    path = directory / f"{name}.json"
    write_manifest(path, value)
    expect_error(tool, path, binary, "MANIFEST_SCHEMA_INVALID")


def test_direct_read_change_detection(module, path: pathlib.Path) -> None:
    original_read = module.os.read
    called = False

    def premature_eof(descriptor: int, count: int) -> bytes:
        nonlocal called
        if not called:
            called = True
            return b""
        return original_read(descriptor, count)

    module.os.read = premature_eof
    try:
        try:
            module.read_regular_file(
                path,
                role="BINARY",
                maximum_bytes=module.MAX_BINARY_BYTES,
                keep_data=False,
            )
        except module.PackageCheckError as error:
            require(error.code == "BINARY_CHANGED_DURING_READ", "short-read error drifted")
        else:
            raise TestFailure("premature EOF was accepted")
    finally:
        module.os.read = original_read


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--tool", required=True, type=pathlib.Path)
    parser.add_argument("--manifest-schema", required=True, type=pathlib.Path)
    parser.add_argument("--result-schema", required=True, type=pathlib.Path)
    parser.add_argument("--built-plugin", required=True, type=pathlib.Path)
    args = parser.parse_args()

    tool = args.tool.resolve(strict=True)
    built_plugin = args.built_plugin.resolve(strict=True)
    manifest_schema = json.loads(args.manifest_schema.resolve(strict=True).read_text(encoding="utf-8"))
    result_schema = json.loads(args.result_schema.resolve(strict=True).read_text(encoding="utf-8"))
    jsonschema.Draft202012Validator.check_schema(manifest_schema)
    jsonschema.Draft202012Validator.check_schema(result_schema)
    manifest_validator = jsonschema.Draft202012Validator(manifest_schema)
    result_validator = jsonschema.Draft202012Validator(result_schema)

    source = tool.read_text(encoding="utf-8")
    for forbidden in (
        "ctypes",
        "dlopen",
        "LoadLibrary",
        "subprocess",
        "importlib",
        "exec(",
        "eval(",
    ):
        require(forbidden not in source, f"checker can execute/load binary through {forbidden}")

    module = load_tool(tool)

    with tempfile.TemporaryDirectory(prefix="aibc-plugin-package-") as temporary:
        root = pathlib.Path(temporary)
        binary = root / "test.so"
        binary.write_bytes(b"owned synthetic plugin bytes\n")
        manifest = root / "manifest.json"
        value = base_manifest(binary)
        write_manifest(manifest, value)
        manifest_validator.validate(value)

        positive_args = [
            "--expected-plugin-id",
            "org.aibc.test",
            "--expected-symbology",
            "hanxin",
            "--expected-os",
            "linux",
            "--expected-architecture",
            "x86_64",
        ]
        first = invoke(tool, manifest, binary, extra=positive_args)
        second = invoke(tool, manifest, binary, extra=positive_args)
        first_value = validate_success(first, result_validator)
        validate_success(second, result_validator)
        require(first.stdout == second.stdout, "canonical result was not deterministic")
        require(first_value["binary"]["sha256"] == sha256(binary), "binary digest drifted")
        require(first_value["manifest"]["sha256"] == sha256(manifest), "manifest digest drifted")

        host_os, host_arch, host_format = host_target()
        mock_manifest = root / "mock-manifest.json"
        mock_value = base_manifest(
            built_plugin,
            operating_system=host_os,
            architecture=host_arch,
            binary_format=host_format,
            plugin_id="org.aibc.mock.no-symbol",
            symbologies=[],
        )
        mock_value["plugin"]["version"] = "0.1.0"
        mock_value["plugin"]["build_fingerprint"] = "aibc-mock-abi1"
        mock_value["runtime"].update(
            {
                "max_payload_bytes": 0,
                "max_symbols": 0,
                "timeout_ms": 0,
            }
        )
        mock_value["capabilities"].update(
            {
                "text_output": "none",
                "geometry_fidelity": "unavailable",
                "validation_metadata": "unavailable",
            }
        )
        mock_value["provenance"].update(
            {
                "source_type": "first_party",
                "sdk_id": "aibc.mock",
                "sdk_version": "0.1.0",
                "sdk_build_fingerprint": "aibc-mock-abi1",
                "license_id": "LicenseRef-AIBC-Internal",
                "redistribution_status": "internal_only",
                "evidence_reference": "plugins/mock/mock_plugin.cpp",
                "sbom_component": "aibc.mock@0.1.0",
            }
        )
        write_manifest(mock_manifest, mock_value)
        manifest_validator.validate(mock_value)
        mock_result = invoke(
            tool,
            mock_manifest,
            built_plugin,
            extra=[
                "--expected-plugin-id",
                "org.aibc.mock.no-symbol",
                "--expected-os",
                host_os,
                "--expected-architecture",
                host_arch,
            ],
        )
        validate_success(mock_result, result_validator)

        missing = copy.deepcopy(value)
        del missing["plugin"]["entry_symbol"]
        missing_path = root / "missing.json"
        write_manifest(missing_path, missing)
        expect_error(tool, missing_path, binary, "MANIFEST_SCHEMA_INVALID")

        extra_value = copy.deepcopy(value)
        extra_value["unexpected"] = True
        extra_path = root / "extra.json"
        write_manifest(extra_path, extra_value)
        expect_error(tool, extra_path, binary, "MANIFEST_SCHEMA_INVALID")

        mutations = {
            "schema-version": lambda item: item.__setitem__("schema_version", "2.0"),
            "abi": lambda item: item["plugin"].__setitem__("abi_version", 65537),
            "entry": lambda item: item["plugin"].__setitem__("entry_symbol", "other"),
            "plugin-id": lambda item: item["plugin"].__setitem__("id", "Bad ID"),
            "version": lambda item: item["plugin"].__setitem__("version", "01.2.3"),
            "filename-traversal": lambda item: item["binary"].__setitem__("filename", "../test.so"),
            "os-format": lambda item: item["binary"].__setitem__("format", "pe"),
            "bool-size": lambda item: item["binary"].__setitem__("size_bytes", True),
            "duplicate-pixel": lambda item: item["capabilities"].__setitem__(
                "pixel_formats", ["gray8", "gray8"]
            ),
            "duplicate-symbol": lambda item: item["capabilities"].__setitem__(
                "symbologies", ["hanxin", "hanxin"]
            ),
            "raw-not-authoritative": lambda item: item["capabilities"].__setitem__(
                "raw_bytes_authoritative", False
            ),
            "process-thread": lambda item: item["runtime"].update(
                {"thread_model": "process_isolated", "isolation": "process_recommended"}
            ),
            "process-isolation": lambda item: item["runtime"].update(
                {"thread_model": "global_serial", "isolation": "process_required"}
            ),
            "license": lambda item: item["provenance"].__setitem__("license_id", "bad\nlicense"),
            "evidence": lambda item: item["provenance"].__setitem__(
                "evidence_reference", "../outside"
            ),
        }
        for name, mutation in mutations.items():
            mutate_and_expect_schema_error(tool, root, binary, value, name, mutation)

        mismatch_name = copy.deepcopy(value)
        mismatch_name["binary"]["filename"] = "other.so"
        mismatch_name_path = root / "mismatch-name.json"
        write_manifest(mismatch_name_path, mismatch_name)
        expect_error(tool, mismatch_name_path, binary, "BINARY_FILENAME_MISMATCH")

        mismatch_size = copy.deepcopy(value)
        mismatch_size["binary"]["size_bytes"] += 1
        mismatch_size_path = root / "mismatch-size.json"
        write_manifest(mismatch_size_path, mismatch_size)
        expect_error(tool, mismatch_size_path, binary, "BINARY_SIZE_MISMATCH")

        mismatch_digest = copy.deepcopy(value)
        mismatch_digest["binary"]["sha256"] = "0" * 64
        mismatch_digest_path = root / "mismatch-digest.json"
        write_manifest(mismatch_digest_path, mismatch_digest)
        expect_error(tool, mismatch_digest_path, binary, "BINARY_DIGEST_MISMATCH")

        duplicate_path = root / "duplicate.json"
        duplicate_path.write_text(
            '{"schema_version":"1.0","schema_version":"1.0"}\n',
            encoding="utf-8",
            newline="\n",
        )
        expect_error(tool, duplicate_path, binary, "MANIFEST_DUPLICATE_KEY")

        malformed_path = root / "malformed.json"
        malformed_path.write_text("{\n", encoding="utf-8", newline="\n")
        expect_error(tool, malformed_path, binary, "MANIFEST_INVALID_JSON")

        utf8_path = root / "invalid-utf8.json"
        utf8_path.write_bytes(b'{"value":"\xff"}\n')
        expect_error(tool, utf8_path, binary, "MANIFEST_INVALID_UTF8")

        bom_path = root / "bom.json"
        bom_path.write_bytes(b"\xef\xbb\xbf{}\n")
        expect_error(tool, bom_path, binary, "MANIFEST_INVALID_UTF8")

        deep: Any = 0
        for _ in range(module.MAX_JSON_DEPTH + 2):
            deep = [deep]
        deep_path = root / "deep.json"
        write_manifest(deep_path, deep)
        expect_error(tool, deep_path, binary, "MANIFEST_JSON_LIMIT_EXCEEDED")

        nodes_path = root / "nodes.json"
        write_manifest(nodes_path, list(range(module.MAX_JSON_NODES + 1)))
        expect_error(tool, nodes_path, binary, "MANIFEST_JSON_LIMIT_EXCEEDED")

        large_manifest = root / "large.json"
        large_manifest.write_bytes(b" " * (module.MAX_MANIFEST_BYTES + 1))
        expect_error(tool, large_manifest, binary, "MANIFEST_TOO_LARGE")

        empty_manifest = root / "empty.json"
        empty_manifest.write_bytes(b"")
        expect_error(tool, empty_manifest, binary, "MANIFEST_EMPTY")

        empty_binary = root / "empty.so"
        empty_binary.write_bytes(b"")
        empty_binary_manifest = copy.deepcopy(value)
        empty_binary_manifest["binary"].update(
            {"filename": empty_binary.name, "size_bytes": 1, "sha256": "0" * 64}
        )
        empty_binary_manifest_path = root / "empty-binary.json"
        write_manifest(empty_binary_manifest_path, empty_binary_manifest)
        expect_error(tool, empty_binary_manifest_path, empty_binary, "BINARY_EMPTY")

        oversized_binary = root / "oversized.so"
        try:
            with oversized_binary.open("wb") as stream:
                stream.truncate(module.MAX_BINARY_BYTES + 1)
        except OSError:
            oversized_binary = None
        if oversized_binary is not None:
            oversized_manifest = copy.deepcopy(value)
            oversized_manifest["binary"].update(
                {
                    "filename": oversized_binary.name,
                    "size_bytes": module.MAX_BINARY_BYTES,
                    "sha256": "0" * 64,
                }
            )
            oversized_manifest_path = root / "oversized-binary.json"
            write_manifest(oversized_manifest_path, oversized_manifest)
            expect_error(tool, oversized_manifest_path, oversized_binary, "BINARY_TOO_LARGE")

        expect_error(
            tool,
            manifest,
            binary,
            "EXPECTED_PLUGIN_ID_MISMATCH",
            extra=["--expected-plugin-id", "org.aibc.other"],
        )
        expect_error(
            tool,
            manifest,
            binary,
            "EXPECTED_SYMBOLOGY_MISSING",
            extra=["--expected-symbology", "qrcode"],
        )
        expect_error(
            tool,
            manifest,
            binary,
            "EXPECTED_OS_MISMATCH",
            extra=["--expected-os", "windows"],
        )
        expect_error(
            tool,
            manifest,
            binary,
            "EXPECTED_ARCHITECTURE_MISMATCH",
            extra=["--expected-architecture", "arm64"],
        )
        expect_error(
            tool,
            manifest,
            binary,
            "INVALID_EXPECTATION",
            extra=["--expected-plugin-id", "Bad ID"],
        )
        expect_error(
            tool,
            manifest,
            binary,
            "INVALID_EXPECTATION",
            extra=["--expected-os", "other"],
        )
        expect_error(
            tool,
            manifest,
            binary,
            "INVALID_EXPECTATION",
            extra=[
                "--expected-symbology",
                "hanxin",
                "--expected-symbology",
                "hanxin",
            ],
        )
        too_many_expectations: list[str] = []
        for _ in range(65):
            too_many_expectations.extend(["--expected-symbology", "hanxin"])
        expect_error(
            tool,
            manifest,
            binary,
            "INVALID_EXPECTATION",
            extra=too_many_expectations,
        )

        manifest_directory = root / "manifest-directory"
        manifest_directory.mkdir()
        expect_error(tool, manifest_directory, binary, "UNSAFE_MANIFEST")
        binary_directory = root / "binary-directory"
        binary_directory.mkdir()
        expect_error(tool, manifest, binary_directory, "UNSAFE_BINARY")

        alias = root / "alias.so"
        try:
            os.link(manifest, alias)
        except OSError:
            pass
        else:
            expect_error(tool, manifest, alias, "FILES_ALIAS")

        symlink_manifest = root / "symlink-manifest.json"
        symlink_binary = root / "symlink-binary.so"
        linked_parent = root / "linked-parent"
        try:
            os.symlink(manifest, symlink_manifest)
            os.symlink(binary, symlink_binary)
            os.symlink(root, linked_parent, target_is_directory=True)
        except OSError:
            pass
        else:
            expect_error(tool, symlink_manifest, binary, "UNSAFE_MANIFEST")
            expect_error(tool, manifest, symlink_binary, "UNSAFE_BINARY")
            expect_error(tool, linked_parent / manifest.name, binary, "UNSAFE_MANIFEST")

        if os.name == "nt":
            ads_manifest = pathlib.Path(os.fspath(manifest) + ":package")
            ads_manifest.write_bytes(manifest.read_bytes())
            unsafe_manifest_paths = [
                ads_manifest,
                pathlib.Path(r"\\server\share\manifest.json"),
                pathlib.Path(r"\\?\C:\manifest.json"),
                pathlib.Path(r"C:manifest.json"),
                root / "NUL",
                root / "manifest. ",
            ]
            for unsafe_manifest in unsafe_manifest_paths:
                expect_error(tool, unsafe_manifest, binary, "UNSAFE_MANIFEST")

            unsafe_binary_paths = [
                pathlib.Path(os.fspath(binary) + ":plugin"),
                pathlib.Path(r"\\server\share\plugin.dll"),
                pathlib.Path(r"\\.\C:\plugin.dll"),
                pathlib.Path(r"C:plugin.dll"),
                root / "CON.dll",
                root / "plugin. ",
            ]
            for unsafe_binary in unsafe_binary_paths:
                expect_error(tool, manifest, unsafe_binary, "UNSAFE_BINARY")

        test_direct_read_change_detection(module, binary)

    print("plugin package checker tests passed")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (TestFailure, jsonschema.ValidationError) as error:
        print(str(error), file=sys.stderr)
        raise SystemExit(1)
