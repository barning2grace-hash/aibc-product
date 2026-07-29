#!/usr/bin/env python3
"""Fail-closed integrity checker for one AIBC decoder plugin package manifest."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import stat
import sys
from dataclasses import dataclass
from typing import Any, Iterable

MAX_MANIFEST_BYTES = 1024 * 1024
MAX_BINARY_BYTES = 1024 * 1024 * 1024
MAX_JSON_DEPTH = 16
MAX_JSON_NODES = 4096
ABI_VERSION = 0x00010000
ENTRY_SYMBOL = "aibc_plugin_query"
REPARSE_POINT_ATTRIBUTE = 0x0400

IDENTIFIER_RE = re.compile(r"^[a-z][a-z0-9._-]{0,63}$")
SEMVER_RE = re.compile(
    r"^(0|[1-9][0-9]{0,9})\."
    r"(0|[1-9][0-9]{0,9})\."
    r"(0|[1-9][0-9]{0,9})"
    r"(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?"
    r"(\+[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?$"
)
VERSION_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+:/@-]{0,127}$")
FINGERPRINT_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+:/@-]{0,255}$")
FILENAME_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+-]{0,127}$")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
LICENSE_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9 ._+:/()@-]{0,127}$")
EVIDENCE_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+:/@#-]{0,511}$")
COMPONENT_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+:/@-]{0,127}$")

WINDOWS_RESERVED_NAMES = frozenset(
    {"con", "prn", "aux", "nul"}
    | {f"com{index}" for index in range(1, 10)}
    | {f"lpt{index}" for index in range(1, 10)}
)

THREAD_MODELS = {
    "reentrant",
    "instance_serial",
    "global_serial",
    "process_isolated",
}
ISOLATION_MODES = {
    "in_process_allowed",
    "process_recommended",
    "process_required",
}
OPERATING_SYSTEMS = {"windows", "linux", "android"}
ARCHITECTURES = {"x86_64", "arm64"}
BINARY_FORMATS = {"pe", "elf"}
PIXEL_FORMATS = {"gray8"}
TEXT_OUTPUTS = {"none", "optional_labeled"}
GEOMETRY_FIDELITY = {"unavailable", "coarse_region", "corners", "polygon"}
VALIDATION_METADATA = {"unavailable", "status_only", "checksum", "ecc"}
SOURCE_TYPES = {"first_party", "authorized_vendor_sdk"}
REDISTRIBUTION_STATES = {"prohibited", "internal_only", "approved"}


class PackageCheckError(Exception):
    def __init__(self, code: str):
        super().__init__(code)
        self.code = code


@dataclass(frozen=True)
class FileSnapshot:
    path: pathlib.Path
    size: int
    sha256: str
    identity: tuple[int, int]
    data: bytes | None = None


def fail(code: str) -> None:
    raise PackageCheckError(code)


def is_reparse(metadata: os.stat_result) -> bool:
    return bool(getattr(metadata, "st_file_attributes", 0) & REPARSE_POINT_ATTRIBUTE)


def reject_unsafe_windows_path(value: pathlib.Path, role: str) -> None:
    if os.name != "nt":
        return
    try:
        raw = os.fspath(value)
    except (TypeError, ValueError):
        fail(f"UNSAFE_{role}")
    if not raw or "\0" in raw:
        fail(f"UNSAFE_{role}")

    normalized = raw.replace("/", "\\")
    pure = pathlib.PureWindowsPath(raw)
    drive = pure.drive
    if (
        normalized.startswith(("\\\\?\\", "\\\\.\\", "\\??\\", "\\\\??\\"))
        or drive.startswith("\\\\")
        or (drive and not pure.root)
        or (pure.root and not drive)
    ):
        fail(f"UNSAFE_{role}")

    remainder = normalized[len(drive) :]
    if ":" in remainder:
        fail(f"UNSAFE_{role}")
    for component in remainder.split("\\"):
        if not component or component in {".", ".."}:
            continue
        if (
            component.rstrip(" .") != component
            or component.split(".", 1)[0].casefold() in WINDOWS_RESERVED_NAMES
        ):
            fail(f"UNSAFE_{role}")


def absolute_path(value: pathlib.Path, role: str) -> pathlib.Path:
    reject_unsafe_windows_path(value, role)
    try:
        return pathlib.Path(os.path.abspath(os.fspath(value)))
    except (OSError, TypeError, ValueError):
        fail("INVALID_PATH")


def validate_path_components(path: pathlib.Path, role: str) -> pathlib.Path:
    path = absolute_path(path, role)
    anchor = pathlib.Path(path.anchor)
    current = anchor
    parts = path.parts
    start = 1 if path.anchor else 0
    for component in parts[start:]:
        current = current / component
        try:
            metadata = os.lstat(current)
        except FileNotFoundError:
            fail(f"{role}_NOT_FOUND")
        except OSError:
            fail(f"{role}_READ_FAILED")
        if stat.S_ISLNK(metadata.st_mode) or is_reparse(metadata):
            fail(f"UNSAFE_{role}")
    return path


def open_readonly_nofollow(raw_path: pathlib.Path, role: str) -> tuple[pathlib.Path, int]:
    path = absolute_path(raw_path, role)
    file_flags = os.O_RDONLY
    file_flags |= getattr(os, "O_CLOEXEC", 0)
    file_flags |= getattr(os, "O_NOFOLLOW", 0)
    file_flags |= getattr(os, "O_BINARY", 0)

    supports_secure_walk = (
        os.name == "posix"
        and os.open in os.supports_dir_fd
        and hasattr(os, "O_DIRECTORY")
        and hasattr(os, "O_NOFOLLOW")
    )
    if not supports_secure_walk:
        path = validate_path_components(path, role)
        try:
            return path, os.open(path, file_flags)
        except FileNotFoundError:
            fail(f"{role}_NOT_FOUND")
        except OSError:
            fail(f"UNSAFE_{role}")

    components = path.parts[1:]
    if not components:
        fail(f"UNSAFE_{role}")
    directory_flags = (
        os.O_RDONLY
        | os.O_DIRECTORY
        | os.O_NOFOLLOW
        | getattr(os, "O_CLOEXEC", 0)
    )
    directory_descriptor = -1
    try:
        try:
            directory_descriptor = os.open(path.anchor, directory_flags)
        except FileNotFoundError:
            fail(f"{role}_NOT_FOUND")
        except OSError:
            fail(f"UNSAFE_{role}")

        for component in components[:-1]:
            try:
                next_descriptor = os.open(
                    component, directory_flags, dir_fd=directory_descriptor
                )
            except FileNotFoundError:
                fail(f"{role}_NOT_FOUND")
            except OSError:
                fail(f"UNSAFE_{role}")
            try:
                metadata = os.fstat(next_descriptor)
                if not stat.S_ISDIR(metadata.st_mode) or is_reparse(metadata):
                    fail(f"UNSAFE_{role}")
            except Exception:
                try:
                    os.close(next_descriptor)
                except OSError:
                    pass
                raise
            os.close(directory_descriptor)
            directory_descriptor = next_descriptor

        try:
            descriptor = os.open(
                components[-1], file_flags, dir_fd=directory_descriptor
            )
        except FileNotFoundError:
            fail(f"{role}_NOT_FOUND")
        except OSError:
            fail(f"UNSAFE_{role}")
        return path, descriptor
    finally:
        if directory_descriptor >= 0:
            try:
                os.close(directory_descriptor)
            except OSError:
                pass


def read_regular_file(
    raw_path: pathlib.Path,
    *,
    role: str,
    maximum_bytes: int,
    keep_data: bool,
) -> FileSnapshot:
    path, descriptor = open_readonly_nofollow(raw_path, role)

    try:
        before = os.fstat(descriptor)
        if not stat.S_ISREG(before.st_mode) or is_reparse(before):
            fail(f"UNSAFE_{role}")
        if before.st_size < 1:
            fail(f"{role}_EMPTY")
        if before.st_size > maximum_bytes:
            fail(f"{role}_TOO_LARGE")

        digest = hashlib.sha256()
        chunks: list[bytes] | None = [] if keep_data else None
        remaining = before.st_size
        while remaining > 0:
            try:
                block = os.read(descriptor, min(1024 * 1024, remaining))
            except OSError:
                fail(f"{role}_READ_FAILED")
            if not block:
                fail(f"{role}_CHANGED_DURING_READ")
            digest.update(block)
            if chunks is not None:
                chunks.append(block)
            remaining -= len(block)
        try:
            extra = os.read(descriptor, 1)
        except OSError:
            fail(f"{role}_READ_FAILED")
        if extra:
            fail(f"{role}_CHANGED_DURING_READ")

        after = os.fstat(descriptor)
        before_facts = (
            before.st_dev,
            before.st_ino,
            before.st_mode,
            before.st_size,
            getattr(before, "st_mtime_ns", int(before.st_mtime * 1_000_000_000)),
            getattr(before, "st_ctime_ns", int(before.st_ctime * 1_000_000_000)),
        )
        after_facts = (
            after.st_dev,
            after.st_ino,
            after.st_mode,
            after.st_size,
            getattr(after, "st_mtime_ns", int(after.st_mtime * 1_000_000_000)),
            getattr(after, "st_ctime_ns", int(after.st_ctime * 1_000_000_000)),
        )
        if before_facts != after_facts:
            fail(f"{role}_CHANGED_DURING_READ")
        data = b"".join(chunks) if chunks is not None else None
        return FileSnapshot(
            path=path,
            size=before.st_size,
            sha256=digest.hexdigest(),
            identity=(before.st_dev, before.st_ino),
            data=data,
        )
    finally:
        try:
            os.close(descriptor)
        except OSError:
            pass


def reject_duplicate_keys(pairs: Iterable[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            fail("MANIFEST_DUPLICATE_KEY")
        result[key] = value
    return result


def validate_json_shape(value: Any) -> None:
    nodes = 0

    def visit(current: Any, depth: int) -> None:
        nonlocal nodes
        nodes += 1
        if nodes > MAX_JSON_NODES or depth > MAX_JSON_DEPTH:
            fail("MANIFEST_JSON_LIMIT_EXCEEDED")
        if isinstance(current, dict):
            for key, child in current.items():
                if type(key) is not str:
                    fail("MANIFEST_INVALID_JSON")
                visit(child, depth + 1)
        elif isinstance(current, list):
            for child in current:
                visit(child, depth + 1)
        elif current is None or type(current) in {str, int, bool}:
            return
        else:
            fail("MANIFEST_INVALID_JSON")

    visit(value, 0)


def parse_manifest(snapshot: FileSnapshot) -> dict[str, Any]:
    if snapshot.data is None:
        fail("INTERNAL_ERROR")
    if snapshot.data.startswith(b"\xef\xbb\xbf"):
        fail("MANIFEST_INVALID_UTF8")
    try:
        text = snapshot.data.decode("utf-8", errors="strict")
    except UnicodeDecodeError:
        fail("MANIFEST_INVALID_UTF8")
    try:
        value = json.loads(text, object_pairs_hook=reject_duplicate_keys)
    except PackageCheckError:
        raise
    except (json.JSONDecodeError, RecursionError):
        fail("MANIFEST_INVALID_JSON")
    validate_json_shape(value)
    if type(value) is not dict:
        fail("MANIFEST_SCHEMA_INVALID")
    return value


def require_object(value: Any, keys: set[str]) -> dict[str, Any]:
    if type(value) is not dict or set(value) != keys:
        fail("MANIFEST_SCHEMA_INVALID")
    return value


def require_string(
    value: Any,
    *,
    minimum: int,
    maximum: int,
    pattern: re.Pattern[str] | None = None,
    allowed: set[str] | None = None,
) -> str:
    if type(value) is not str or not minimum <= len(value) <= maximum:
        fail("MANIFEST_SCHEMA_INVALID")
    if pattern is not None and pattern.fullmatch(value) is None:
        fail("MANIFEST_SCHEMA_INVALID")
    if allowed is not None and value not in allowed:
        fail("MANIFEST_SCHEMA_INVALID")
    return value


def require_integer(value: Any, minimum: int, maximum: int) -> int:
    if type(value) is not int or value < minimum or value > maximum:
        fail("MANIFEST_SCHEMA_INVALID")
    return value


def require_boolean(value: Any) -> bool:
    if type(value) is not bool:
        fail("MANIFEST_SCHEMA_INVALID")
    return value


def require_string_array(
    value: Any,
    *,
    minimum: int,
    maximum: int,
    allowed: set[str] | None = None,
    pattern: re.Pattern[str] | None = None,
) -> list[str]:
    if type(value) is not list or not minimum <= len(value) <= maximum:
        fail("MANIFEST_SCHEMA_INVALID")
    result: list[str] = []
    seen: set[str] = set()
    for item in value:
        current = require_string(
            item,
            minimum=1,
            maximum=64,
            pattern=pattern,
            allowed=allowed,
        )
        if current in seen:
            fail("MANIFEST_SCHEMA_INVALID")
        seen.add(current)
        result.append(current)
    return result


def validate_manifest(value: dict[str, Any]) -> dict[str, Any]:
    root = require_object(
        value,
        {
            "schema_version",
            "kind",
            "plugin",
            "binary",
            "runtime",
            "capabilities",
            "provenance",
        },
    )
    if root["schema_version"] != "1.0" or root["kind"] != "aibc-decoder-plugin-package":
        fail("MANIFEST_SCHEMA_INVALID")

    plugin = require_object(
        root["plugin"],
        {"id", "version", "build_fingerprint", "abi_version", "entry_symbol"},
    )
    plugin_id = require_string(plugin["id"], minimum=1, maximum=64, pattern=IDENTIFIER_RE)
    plugin_version = require_string(plugin["version"], minimum=5, maximum=128, pattern=SEMVER_RE)
    build_fingerprint = require_string(
        plugin["build_fingerprint"], minimum=1, maximum=256, pattern=FINGERPRINT_RE
    )
    if require_integer(plugin["abi_version"], ABI_VERSION, ABI_VERSION) != ABI_VERSION:
        fail("MANIFEST_SCHEMA_INVALID")
    if plugin["entry_symbol"] != ENTRY_SYMBOL:
        fail("MANIFEST_SCHEMA_INVALID")

    binary = require_object(
        root["binary"],
        {"filename", "size_bytes", "sha256", "os", "architecture", "format"},
    )
    filename = require_string(binary["filename"], minimum=1, maximum=128, pattern=FILENAME_RE)
    binary_size = require_integer(binary["size_bytes"], 1, MAX_BINARY_BYTES)
    binary_sha256 = require_string(binary["sha256"], minimum=64, maximum=64, pattern=SHA256_RE)
    operating_system = require_string(
        binary["os"], minimum=1, maximum=16, allowed=OPERATING_SYSTEMS
    )
    architecture = require_string(
        binary["architecture"], minimum=1, maximum=16, allowed=ARCHITECTURES
    )
    binary_format = require_string(
        binary["format"], minimum=1, maximum=8, allowed=BINARY_FORMATS
    )
    if operating_system == "windows":
        if binary_format != "pe" or not filename.endswith(".dll"):
            fail("MANIFEST_SCHEMA_INVALID")
    elif binary_format != "elf" or not filename.endswith(".so"):
        fail("MANIFEST_SCHEMA_INVALID")

    runtime = require_object(
        root["runtime"],
        {
            "thread_model",
            "isolation",
            "max_width",
            "max_height",
            "max_payload_bytes",
            "max_symbols",
            "timeout_ms",
        },
    )
    thread_model = require_string(
        runtime["thread_model"], minimum=1, maximum=32, allowed=THREAD_MODELS
    )
    isolation = require_string(
        runtime["isolation"], minimum=1, maximum=32, allowed=ISOLATION_MODES
    )
    require_integer(runtime["max_width"], 1, 0xFFFFFFFF)
    require_integer(runtime["max_height"], 1, 0xFFFFFFFF)
    require_integer(runtime["max_payload_bytes"], 0, 0xFFFFFFFF)
    require_integer(runtime["max_symbols"], 0, 65535)
    require_integer(runtime["timeout_ms"], 0, 600000)
    if thread_model == "process_isolated" and isolation != "process_required":
        fail("MANIFEST_SCHEMA_INVALID")
    if isolation == "process_required" and thread_model != "process_isolated":
        fail("MANIFEST_SCHEMA_INVALID")

    capabilities = require_object(
        root["capabilities"],
        {
            "pixel_formats",
            "symbologies",
            "orientation_metadata",
            "raw_bytes_authoritative",
            "text_output",
            "geometry_fidelity",
            "validation_metadata",
        },
    )
    pixel_formats = require_string_array(
        capabilities["pixel_formats"], minimum=1, maximum=16, allowed=PIXEL_FORMATS
    )
    symbologies = require_string_array(
        capabilities["symbologies"], minimum=0, maximum=64, pattern=IDENTIFIER_RE
    )
    require_boolean(capabilities["orientation_metadata"])
    if require_boolean(capabilities["raw_bytes_authoritative"]) is not True:
        fail("MANIFEST_SCHEMA_INVALID")
    require_string(capabilities["text_output"], minimum=1, maximum=32, allowed=TEXT_OUTPUTS)
    require_string(
        capabilities["geometry_fidelity"],
        minimum=1,
        maximum=32,
        allowed=GEOMETRY_FIDELITY,
    )
    require_string(
        capabilities["validation_metadata"],
        minimum=1,
        maximum=32,
        allowed=VALIDATION_METADATA,
    )

    provenance = require_object(
        root["provenance"],
        {
            "source_type",
            "sdk_id",
            "sdk_version",
            "sdk_build_fingerprint",
            "license_id",
            "redistribution_status",
            "evidence_reference",
            "sbom_component",
        },
    )
    source_type = require_string(
        provenance["source_type"], minimum=1, maximum=32, allowed=SOURCE_TYPES
    )
    require_string(provenance["sdk_id"], minimum=1, maximum=64, pattern=IDENTIFIER_RE)
    require_string(provenance["sdk_version"], minimum=1, maximum=128, pattern=VERSION_RE)
    require_string(
        provenance["sdk_build_fingerprint"],
        minimum=1,
        maximum=256,
        pattern=FINGERPRINT_RE,
    )
    require_string(provenance["license_id"], minimum=1, maximum=128, pattern=LICENSE_RE)
    redistribution_status = require_string(
        provenance["redistribution_status"],
        minimum=1,
        maximum=32,
        allowed=REDISTRIBUTION_STATES,
    )
    evidence_reference = require_string(
        provenance["evidence_reference"],
        minimum=1,
        maximum=512,
        pattern=EVIDENCE_RE,
    )
    require_string(
        provenance["sbom_component"], minimum=1, maximum=128, pattern=COMPONENT_RE
    )

    return {
        "plugin_id": plugin_id,
        "plugin_version": plugin_version,
        "build_fingerprint": build_fingerprint,
        "binary_filename": filename,
        "binary_size": binary_size,
        "binary_sha256": binary_sha256,
        "os": operating_system,
        "architecture": architecture,
        "format": binary_format,
        "pixel_formats": pixel_formats,
        "symbologies": symbologies,
        "source_type": source_type,
        "redistribution_status": redistribution_status,
        "evidence_reference": evidence_reference,
    }


def validate_expectation_identifier(value: str | None) -> str | None:
    if value is None:
        return None
    if IDENTIFIER_RE.fullmatch(value) is None:
        fail("INVALID_EXPECTATION")
    return value


def check_expectations(
    facts: dict[str, Any],
    *,
    expected_plugin_id: str | None,
    expected_symbologies: list[str],
    expected_os: str | None,
    expected_architecture: str | None,
) -> None:
    expected_plugin_id = validate_expectation_identifier(expected_plugin_id)
    if expected_plugin_id is not None and facts["plugin_id"] != expected_plugin_id:
        fail("EXPECTED_PLUGIN_ID_MISMATCH")
    if len(expected_symbologies) > 64:
        fail("INVALID_EXPECTATION")
    seen_symbologies: set[str] = set()
    for expected in expected_symbologies:
        validate_expectation_identifier(expected)
        if expected in seen_symbologies:
            fail("INVALID_EXPECTATION")
        seen_symbologies.add(expected)
        if expected not in facts["symbologies"]:
            fail("EXPECTED_SYMBOLOGY_MISSING")
    if expected_os is not None:
        if expected_os not in OPERATING_SYSTEMS:
            fail("INVALID_EXPECTATION")
        if facts["os"] != expected_os:
            fail("EXPECTED_OS_MISMATCH")
    if expected_architecture is not None:
        if expected_architecture not in ARCHITECTURES:
            fail("INVALID_EXPECTATION")
        if facts["architecture"] != expected_architecture:
            fail("EXPECTED_ARCHITECTURE_MISMATCH")


def build_result(
    manifest: FileSnapshot,
    binary: FileSnapshot,
    facts: dict[str, Any],
) -> dict[str, Any]:
    return {
        "schema_version": "1.0",
        "kind": "aibc-decoder-plugin-package-check-result",
        "status": "integrity_verified",
        "claims_trust": "provided_untrusted",
        "manifest": {"sha256": manifest.sha256, "size_bytes": manifest.size},
        "binary": {
            "filename": facts["binary_filename"],
            "sha256": binary.sha256,
            "size_bytes": binary.size,
            "os": facts["os"],
            "architecture": facts["architecture"],
            "format": facts["format"],
        },
        "plugin": {
            "id": facts["plugin_id"],
            "version": facts["plugin_version"],
            "build_fingerprint": facts["build_fingerprint"],
            "abi_version": ABI_VERSION,
        },
        "capabilities": {
            "pixel_formats": sorted(facts["pixel_formats"]),
            "symbologies": sorted(facts["symbologies"]),
        },
        "provenance": {
            "source_type": facts["source_type"],
            "redistribution_status": facts["redistribution_status"],
            "evidence_reference": facts["evidence_reference"],
        },
    }


def run(args: argparse.Namespace) -> dict[str, Any]:
    manifest = read_regular_file(
        args.manifest, role="MANIFEST", maximum_bytes=MAX_MANIFEST_BYTES, keep_data=True
    )
    binary = read_regular_file(
        args.binary, role="BINARY", maximum_bytes=MAX_BINARY_BYTES, keep_data=False
    )
    if manifest.identity == binary.identity:
        fail("FILES_ALIAS")
    value = parse_manifest(manifest)
    facts = validate_manifest(value)
    if pathlib.Path(facts["binary_filename"]).name != binary.path.name:
        fail("BINARY_FILENAME_MISMATCH")
    if facts["binary_size"] != binary.size:
        fail("BINARY_SIZE_MISMATCH")
    if facts["binary_sha256"] != binary.sha256:
        fail("BINARY_DIGEST_MISMATCH")
    check_expectations(
        facts,
        expected_plugin_id=args.expected_plugin_id,
        expected_symbologies=args.expected_symbology,
        expected_os=args.expected_os,
        expected_architecture=args.expected_architecture,
    )
    return build_result(manifest, binary, facts)


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, type=pathlib.Path)
    parser.add_argument("--binary", required=True, type=pathlib.Path)
    parser.add_argument("--expected-plugin-id")
    parser.add_argument("--expected-symbology", action="append", default=[])
    parser.add_argument("--expected-os")
    parser.add_argument("--expected-architecture")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    try:
        result = run(parse_args(sys.argv[1:] if argv is None else argv))
        sys.stdout.write(json.dumps(result, ensure_ascii=False, sort_keys=True, separators=(",", ":")))
        sys.stdout.write("\n")
        return 0
    except PackageCheckError as error:
        sys.stderr.write(error.code + "\n")
        return 1
    except MemoryError:
        sys.stderr.write("OUT_OF_MEMORY\n")
        return 1
    except KeyboardInterrupt:
        sys.stderr.write("CANCELLED\n")
        return 1
    except Exception:
        sys.stderr.write("INTERNAL_ERROR\n")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
