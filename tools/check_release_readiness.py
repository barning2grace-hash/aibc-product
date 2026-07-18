#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import stat
import sys
from typing import Any

from create_source_revision_manifest import SourceManifestError, collect_source_state


FILE_ATTRIBUTE_REPARSE_POINT = 0x0400
SHA256_PATTERN = re.compile(r"[0-9a-f]{64}")
VERSION_PATTERN = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")
ABI_VERSION_PATTERN = re.compile(r"[0-9]+\.[0-9]+")
BLOCKER_PATTERN = re.compile(r"[A-Z][A-Z0-9_]+")
SAFE_PATH_SEGMENT_PATTERN = re.compile(r"[A-Za-z0-9@._+-]+")
SPDX_IDENTIFIER_PATTERN = re.compile(
    r"(?:LicenseRef-[A-Za-z0-9.-]+|[A-Za-z0-9][A-Za-z0-9.-]*\+?)"
)
SUPPORTED_SPDX_LICENSE_IDS = frozenset(
    {
        "Apache-2.0",
        "BSD-2-Clause",
        "BSD-3-Clause",
        "CC0-1.0",
        "ISC",
        "MIT",
        "MPL-2.0",
    }
)
SUPPORTED_SPDX_EXCEPTION_IDS = frozenset()
MAX_POLICY_BYTES = 1024 * 1024
MAX_EVIDENCE_BYTES = 16 * 1024 * 1024
MAX_MANIFEST_ENTRIES = 10000

EXPECTED_PROFILES = {
    "linux-x86_64": ("linux", "x86_64", "gnu-compatible"),
    "windows-mingw-x86_64": ("windows", "x86_64", "mingw"),
    "windows-msvc-x86_64": ("windows", "x86_64", "msvc"),
}

EXPECTED_COMMON_REQUIRED_PATHS = frozenset(
    {
        "include/aibc/aibc.h",
        "include/aibc/aibc.hpp",
        "include/aibc/aibc_plugin.h",
        "include/aibc/aibc_version.h",
        "lib/cmake/AIBC/AIBCConfig.cmake",
        "lib/cmake/AIBC/AIBCConfigVersion.cmake",
        "lib/cmake/AIBC/AIBCTargets.cmake",
        "share/aibc/schemas/native/worker-request.v1.1.schema.json",
        "share/aibc/schemas/release/release-policy.v1.schema.json",
        "share/aibc/schemas/release/release-readiness-result.v1.schema.json",
        "share/aibc/schemas/release/release-readiness-result.v1.1.schema.json",
        "share/aibc/schemas/release/source-revision-manifest.v1.schema.json",
        "share/doc/aibc/PACKAGING_AND_LICENSE_READINESS.md",
        "share/doc/aibc/README.md",
        "share/doc/aibc/THIRD_PARTY_NOTICES.md",
    }
)

EXPECTED_COMMON_FORBIDDEN_PREFIXES = frozenset(
    {"include/aibc/internal/", "services/", "src/", "tests/"}
)

EXPECTED_PROFILE_PATHS = {
    "linux-x86_64": frozenset(
        {
            "bin/aibc",
            "bin/aibc-worker",
            "lib/aibc/plugins/aibc_mock_decoder.so",
            "lib/libaibc.so",
            "lib/libaibc.so.0.1.0",
            "lib/libaibc.so.1",
        }
    ),
    "windows-mingw-x86_64": frozenset(
        {
            "bin/aibc-worker.exe",
            "bin/aibc.dll",
            "bin/aibc.exe",
            "bin/aibc/plugins/aibc_mock_decoder.dll",
            "lib/libaibc.dll.a",
        }
    ),
    "windows-msvc-x86_64": frozenset(
        {
            "bin/aibc-worker.exe",
            "bin/aibc.dll",
            "bin/aibc.exe",
            "bin/aibc/plugins/aibc_mock_decoder.dll",
            "lib/aibc.lib",
        }
    ),
}

EXPECTED_REQUIRED_SYMLINKS = {
    "linux-x86_64": {
        "lib/libaibc.so": "libaibc.so.1",
        "lib/libaibc.so.1": "libaibc.so.0.1.0",
    },
    "windows-mingw-x86_64": {},
    "windows-msvc-x86_64": {},
}

EXPECTED_FORBIDDEN_PATHS = {
    "linux-x86_64": frozenset(
        {
            "lib/ld-linux-x86-64.so.2",
            "lib/libc.so.6",
            "lib/libgcc_s.so.1",
            "lib/libm.so.6",
            "lib/libstdc++.so.6",
            "lib64/ld-linux-x86-64.so.2",
            "lib64/libc.so.6",
            "lib64/libgcc_s.so.1",
            "lib64/libm.so.6",
            "lib64/libstdc++.so.6",
        }
    ),
    "windows-mingw-x86_64": frozenset(
        {
            "bin/libgcc_s_seh-1.dll",
            "bin/libstdc++-6.dll",
            "bin/libwinpthread-1.dll",
        }
    ),
    "windows-msvc-x86_64": frozenset(
        {
            "bin/MSVCP140.dll",
            "bin/VCRUNTIME140.dll",
            "bin/VCRUNTIME140_1.dll",
        }
    ),
}

WINDOWS_RESERVED_NAMES = frozenset(
    {"con", "prn", "aux", "nul"}
    | {f"com{index}" for index in range(1, 10)}
    | {f"lpt{index}" for index in range(1, 10)}
)

EXPECTED_RUNTIME_POLICIES = {
    "linux-x86_64": {
        "ownership": "system_prerequisite",
        "status": "documented",
        "external_prerequisites": [
            "ld-linux-x86-64.so.2",
            "libc.so.6",
            "libgcc_s.so.1",
            "libm.so.6",
            "libstdc++.so.6",
        ],
        "unresolved_dependencies": [],
        "blocker_code": None,
    },
    "windows-mingw-x86_64": {
        "ownership": "application_bundle_pending_review",
        "status": "unresolved",
        "external_prerequisites": [],
        "unresolved_dependencies": [
            "libgcc_s_seh-1.dll",
            "libstdc++-6.dll",
            "libwinpthread-1.dll",
        ],
        "blocker_code": "WINDOWS_MINGW_RUNTIME_REDISTRIBUTION_UNRESOLVED",
    },
    "windows-msvc-x86_64": {
        "ownership": "system_prerequisite_pending_verification",
        "status": "unresolved",
        "external_prerequisites": [
            "Microsoft Visual C++ Redistributable",
            "Universal C Runtime",
        ],
        "unresolved_dependencies": [
            "MSVCP140.dll",
            "VCRUNTIME140.dll",
            "VCRUNTIME140_1.dll",
        ],
        "blocker_code": "WINDOWS_MSVC_RUNTIME_PREREQUISITE_UNVERIFIED",
    },
}

GLOBAL_GATES = {
    "remote_ci": ("missing", "verified", "REMOTE_CI_EVIDENCE_MISSING"),
    "reproducibility": (
        "local_only",
        "independent_host_verified",
        "REPRODUCIBILITY_INDEPENDENT_HOST_MISSING",
    ),
    "signature": ("not_generated", "verified", "SIGNATURE_NOT_GENERATED"),
    "provenance": ("not_generated", "verified", "PROVENANCE_NOT_GENERATED"),
}

EVIDENCE_KINDS = {
    "remote_ci": "remote_ci",
    "reproducibility": "independent_reproducibility",
    "signature": "signature_verification",
    "provenance": "provenance_verification",
}


class ReadinessError(RuntimeError):
    def __init__(self, code: str) -> None:
        super().__init__(code)
        self.code = code


class StrictArgumentParser(argparse.ArgumentParser):
    def error(self, message: str) -> None:
        del message
        raise ReadinessError("INVALID_ARGUMENTS")


def fail(code: str) -> None:
    raise ReadinessError(code)


def is_windows_reparse(metadata: os.stat_result) -> bool:
    return os.name == "nt" and bool(
        getattr(metadata, "st_file_attributes", 0) & FILE_ATTRIBUTE_REPARSE_POINT
    )


def is_plain_regular_file(path: pathlib.Path) -> bool:
    try:
        metadata = path.lstat()
    except OSError:
        return False
    return (
        stat.S_ISREG(metadata.st_mode)
        and not path.is_symlink()
        and not is_windows_reparse(metadata)
    )


def reject_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            fail("JSON_DUPLICATE_KEY")
        result[key] = value
    return result


def reject_nonfinite(value: str) -> None:
    del value
    fail("JSON_NONFINITE_NUMBER")


def load_json(path: pathlib.Path, maximum_bytes: int, error_code: str) -> Any:
    document, _ = load_external_json_snapshot(path, maximum_bytes, error_code)
    return document


def parse_json_payload(payload: bytes, error_code: str) -> Any:
    try:
        return json.loads(
            payload.decode("utf-8", errors="strict"),
            object_pairs_hook=reject_duplicate_keys,
            parse_constant=reject_nonfinite,
        )
    except (UnicodeError, json.JSONDecodeError, RecursionError):
        fail(error_code)


def load_external_json_snapshot(
    path: pathlib.Path, maximum_bytes: int, error_code: str
) -> tuple[Any, str]:
    flags = os.O_RDONLY
    if hasattr(os, "O_BINARY"):
        flags |= os.O_BINARY
    if hasattr(os, "O_NOFOLLOW"):
        flags |= os.O_NOFOLLOW
    descriptor = -1
    try:
        descriptor = os.open(path, flags)
        before = os.fstat(descriptor)
        if (
            not stat.S_ISREG(before.st_mode)
            or is_windows_reparse(before)
            or before.st_size > maximum_bytes
        ):
            fail(error_code)
        chunks: list[bytes] = []
        remaining = maximum_bytes + 1
        while remaining > 0:
            block = os.read(descriptor, min(1024 * 1024, remaining))
            if not block:
                break
            chunks.append(block)
            remaining -= len(block)
        payload = b"".join(chunks)
        after = os.fstat(descriptor)
        identity_before = (
            before.st_dev,
            before.st_ino,
            before.st_size,
            getattr(before, "st_mtime_ns", None),
        )
        identity_after = (
            after.st_dev,
            after.st_ino,
            after.st_size,
            getattr(after, "st_mtime_ns", None),
        )
        if (
            len(payload) > maximum_bytes
            or len(payload) != before.st_size
            or identity_before != identity_after
        ):
            fail(error_code)
    except ReadinessError:
        raise
    except OSError:
        fail(error_code)
    finally:
        if descriptor >= 0:
            os.close(descriptor)
    return parse_json_payload(payload, error_code), hashlib.sha256(payload).hexdigest()


def sha256_file(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    try:
        with path.open("rb") as source:
            for block in iter(lambda: source.read(1024 * 1024), b""):
                digest.update(block)
    except OSError:
        fail("EVIDENCE_FILE_INVALID")
    return digest.hexdigest()


def canonical_sha256(value: Any) -> str:
    payload = json.dumps(
        value,
        ensure_ascii=True,
        sort_keys=True,
        separators=(",", ":"),
    ).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def policy_contract_sha256(policy: dict[str, Any]) -> str:
    sbom = policy["sbom"]
    contract = {
        "schema_version": policy["schema_version"],
        "product": policy["product"],
        "license": policy["license"],
        "sbom": {
            "format": sbom["format"],
            "inputs": sbom["inputs"],
            "native_production_dependencies": sbom["native_production_dependencies"],
            "mcp_direct_dependencies": sbom["mcp_direct_dependencies"],
        },
        "common_required_paths": policy["common_required_paths"],
        "common_forbidden_prefixes": policy["common_forbidden_prefixes"],
        "profiles": policy["profiles"],
    }
    return canonical_sha256(contract)


def manifest_set_sha256(
    product: dict[str, Any], records: list[dict[str, str]]
) -> str:
    contract = {
        "kind": "aibc-profile-manifest-set",
        "schema_version": "1.0",
        "product": product["name"],
        "product_version": product["version"],
        "digest_algorithm": "sha256",
        "profiles": records,
    }
    return canonical_sha256(contract)


def source_inputs_sha256(root: pathlib.Path, inputs: list[str]) -> str:
    records: list[dict[str, str]] = []
    for relative in inputs:
        if relative == "packaging/release-policy.v1.json":
            continue
        path = repository_file(root, relative, "SBOM_INPUT_INVALID")
        records.append({"path": relative, "sha256": sha256_file(path)})
    return canonical_sha256(records)


def require_object(value: Any, keys: set[str], code: str = "POLICY_SCHEMA_INVALID") -> dict[str, Any]:
    if not isinstance(value, dict) or set(value) != keys:
        fail(code)
    return value


def require_list(value: Any, code: str = "POLICY_SCHEMA_INVALID") -> list[Any]:
    if not isinstance(value, list):
        fail(code)
    return value


def require_string(value: Any, code: str = "POLICY_SCHEMA_INVALID") -> str:
    if not isinstance(value, str):
        fail(code)
    return value


def require_optional_path_pair(
    item: dict[str, Any], pending_status: str, verified_status: str, code: str
) -> None:
    status = item["status"]
    if status not in (pending_status, verified_status):
        fail(code)
    if status == pending_status:
        if item["artifact_file"] is not None or item["artifact_sha256"] is not None:
            fail(code)
        return
    validate_repository_path(item["artifact_file"], code)
    digest = require_string(item["artifact_sha256"], code)
    if SHA256_PATTERN.fullmatch(digest) is None:
        fail(code)


def validate_spdx_expression(value: Any, code: str) -> set[str]:
    expression = require_string(value, code)
    if not expression or len(expression) > 128:
        fail(code)
    tokens: list[str] = []
    position = 0
    while position < len(expression):
        if expression[position].isspace():
            position += 1
            continue
        if expression[position] in "()":
            tokens.append(expression[position])
            position += 1
            continue
        match = SPDX_IDENTIFIER_PATTERN.match(expression, position)
        if match is None:
            fail(code)
        token = match.group(0)
        tokens.append(token)
        position = match.end()
    if not tokens:
        fail(code)

    cursor = 0

    def parse_primary() -> tuple[bool, set[str]]:
        nonlocal cursor
        if cursor >= len(tokens):
            fail(code)
        token = tokens[cursor]
        if token == "(":
            cursor += 1
            references = parse_or()
            if cursor >= len(tokens) or tokens[cursor] != ")":
                fail(code)
            cursor += 1
            return False, references
        if token in {"AND", "OR", "WITH", ")"}:
            fail(code)
        if not token.startswith("LicenseRef-") and token not in SUPPORTED_SPDX_LICENSE_IDS:
            fail(code)
        cursor += 1
        references = {token} if token.startswith("LicenseRef-") else set()
        return True, references

    def parse_with() -> set[str]:
        nonlocal cursor
        simple, references = parse_primary()
        if cursor < len(tokens) and tokens[cursor] == "WITH":
            if not simple or references:
                fail(code)
            cursor += 1
            if cursor >= len(tokens):
                fail(code)
            exception = tokens[cursor]
            if exception in {"AND", "OR", "WITH", "(", ")"} or exception.startswith(
                "LicenseRef-"
            ) or exception not in SUPPORTED_SPDX_EXCEPTION_IDS:
                fail(code)
            cursor += 1
        return references

    def parse_and() -> set[str]:
        nonlocal cursor
        references = parse_with()
        while cursor < len(tokens) and tokens[cursor] == "AND":
            cursor += 1
            references |= parse_with()
        return references

    def parse_or() -> set[str]:
        nonlocal cursor
        references = parse_and()
        while cursor < len(tokens) and tokens[cursor] == "OR":
            cursor += 1
            references |= parse_and()
        return references

    references = parse_or()
    if cursor != len(tokens):
        fail(code)
    return references


def validate_repository_path(value: Any, code: str, prefix: bool = False) -> str:
    path = require_string(value, code)
    if len(path) > 240 or not path or "\\" in path or "\0" in path:
        fail(code)
    if prefix:
        if not path.endswith("/"):
            fail(code)
        path_to_check = path[:-1]
    else:
        if path.endswith("/"):
            fail(code)
        path_to_check = path
    pure = pathlib.PurePosixPath(path_to_check)
    components = pure.parts
    if (
        pure.is_absolute()
        or pathlib.PureWindowsPath(path_to_check).is_absolute()
        or any(part in ("", ".", "..") for part in components)
        or "//" in path_to_check
        or pure.as_posix() != path_to_check
        or any(
            SAFE_PATH_SEGMENT_PATTERN.fullmatch(part) is None
            or part.endswith((".", " "))
            or part.split(".", 1)[0].casefold() in WINDOWS_RESERVED_NAMES
            for part in components
        )
    ):
        fail(code)
    return path


def repository_file(root: pathlib.Path, relative: Any, code: str) -> pathlib.Path:
    safe = validate_repository_path(relative, code)
    current = root
    for part in pathlib.PurePosixPath(safe).parts:
        current = current / part
        try:
            metadata = current.lstat()
        except OSError:
            fail(code)
        if current.is_symlink() or is_windows_reparse(metadata):
            fail(code)
    if not is_plain_regular_file(current):
        fail(code)
    return current


def unique_strings(
    value: Any, code: str, *, repository_paths: bool = False, prefixes: bool = False
) -> list[str]:
    values = require_list(value, code)
    result: list[str] = []
    for item in values:
        if repository_paths or prefixes:
            parsed = validate_repository_path(item, code, prefix=prefixes)
        else:
            parsed = require_string(item, code)
            if not parsed or len(parsed) > 128:
                fail(code)
        result.append(parsed)
    if len(set(result)) != len(result):
        fail(code)
    return result


def validate_product(root: pathlib.Path, product: dict[str, Any]) -> None:
    require_object(product, {"name", "version", "abi_version"})
    if product["name"] != "aibc":
        fail("PRODUCT_IDENTITY_DRIFT")
    version = require_string(product["version"])
    abi_version = require_string(product["abi_version"])
    if VERSION_PATTERN.fullmatch(version) is None or ABI_VERSION_PATTERN.fullmatch(abi_version) is None:
        fail("PRODUCT_IDENTITY_DRIFT")

    cmake = repository_file(root, "CMakeLists.txt", "PRODUCT_IDENTITY_DRIFT").read_text(
        encoding="utf-8"
    )
    match = re.search(r"project\(aibc VERSION ([0-9]+\.[0-9]+\.[0-9]+) LANGUAGES C CXX\)", cmake)
    if match is None or match.group(1) != version:
        fail("PRODUCT_IDENTITY_DRIFT")

    header = repository_file(
        root, "include/aibc/aibc_version.h", "PRODUCT_IDENTITY_DRIFT"
    ).read_text(encoding="utf-8")
    version_parts = version.split(".")
    for macro, expected in zip(
        ("AIBC_VERSION_MAJOR", "AIBC_VERSION_MINOR", "AIBC_VERSION_PATCH"),
        version_parts,
        strict=True,
    ):
        match = re.search(rf"#define {macro} ([0-9]+)", header)
        if match is None or match.group(1) != expected:
            fail("PRODUCT_IDENTITY_DRIFT")
    major_text, minor_text = abi_version.split(".")
    if (
        re.search(r"#define AIBC_ABI_VERSION_MAJOR ([0-9]+)", header) is None
        or re.search(r"#define AIBC_ABI_VERSION_MINOR ([0-9]+)", header) is None
    ):
        fail("PRODUCT_IDENTITY_DRIFT")
    major = re.search(r"#define AIBC_ABI_VERSION_MAJOR ([0-9]+)", header)
    minor = re.search(r"#define AIBC_ABI_VERSION_MINOR ([0-9]+)", header)
    if major is None or minor is None or major.group(1) != major_text or minor.group(1) != minor_text:
        fail("PRODUCT_IDENTITY_DRIFT")


def npm_package_name(lock_path: str) -> str:
    marker = "/node_modules/"
    if marker in lock_path:
        name = lock_path.rsplit(marker, 1)[1]
    elif lock_path.startswith("node_modules/"):
        name = lock_path[len("node_modules/") :]
    else:
        fail("DEPENDENCY_LOCK_DRIFT")
    if (
        not name
        or len(name) > 128
        or re.fullmatch(r"(?:@[A-Za-z0-9._-]+/)?[A-Za-z0-9._-]+", name) is None
    ):
        fail("DEPENDENCY_LOCK_DRIFT")
    return name


def npm_spdx_package_id(lock_path: str, name: str) -> str:
    normalized = re.sub(r"[^A-Za-z0-9.-]+", "-", name).strip("-")
    suffix = hashlib.sha256(lock_path.encode("utf-8")).hexdigest()[:16]
    return f"SPDXRef-Npm-{normalized}-{suffix}"


def resolve_npm_dependency(
    packages: dict[str, Any], source_path: str, dependency_name: str
) -> str:
    base = source_path
    while True:
        candidate = (
            f"{base}/node_modules/{dependency_name}"
            if base
            else f"node_modules/{dependency_name}"
        )
        if candidate in packages:
            return candidate
        if not base:
            fail("DEPENDENCY_LOCK_DRIFT")
        marker = base.rfind("/node_modules/")
        base = base[:marker] if marker >= 0 else ""


def validate_dependencies(
    root: pathlib.Path, sbom: dict[str, Any], version: str
) -> tuple[dict[str, dict[str, str]], set[tuple[str | None, str]]]:
    if require_list(sbom["native_production_dependencies"]) != []:
        fail("NATIVE_DEPENDENCY_INVENTORY_DRIFT")

    dependencies = require_list(sbom["mcp_direct_dependencies"])
    inventory: dict[str, tuple[str, str]] = {}
    names: list[str] = []
    for item in dependencies:
        dependency = require_object(item, {"name", "version", "license"})
        name = require_string(dependency["name"])
        dependency_version = require_string(dependency["version"])
        license_name = require_string(dependency["license"])
        if (
            not name
            or len(name) > 128
            or VERSION_PATTERN.fullmatch(dependency_version) is None
            or not license_name
            or len(license_name) > 64
            or name in inventory
        ):
            fail("DEPENDENCY_INVENTORY_DRIFT")
        inventory[name] = (dependency_version, license_name)
        names.append(name)
    if names != sorted(names):
        fail("DEPENDENCY_INVENTORY_DRIFT")

    package_path = repository_file(
        root, "services/aibc-mcp/package.json", "DEPENDENCY_INVENTORY_DRIFT"
    )
    package = load_json(package_path, MAX_POLICY_BYTES, "DEPENDENCY_INVENTORY_DRIFT")
    if not isinstance(package, dict) or package.get("version") != version:
        fail("DEPENDENCY_INVENTORY_DRIFT")
    package_dependencies = package.get("dependencies")
    expected_versions = {name: data[0] for name, data in inventory.items()}
    if package_dependencies != expected_versions:
        fail("DEPENDENCY_INVENTORY_DRIFT")

    lock_path = repository_file(
        root, "services/aibc-mcp/package-lock.json", "DEPENDENCY_LOCK_DRIFT"
    )
    lock = load_json(lock_path, MAX_EVIDENCE_BYTES, "DEPENDENCY_LOCK_DRIFT")
    if not isinstance(lock, dict) or lock.get("lockfileVersion") != 3:
        fail("DEPENDENCY_LOCK_DRIFT")
    packages = lock.get("packages")
    if not isinstance(packages, dict) or not isinstance(packages.get(""), dict):
        fail("DEPENDENCY_LOCK_DRIFT")
    root_package = packages[""]
    if root_package.get("version") != version or root_package.get("dependencies") != expected_versions:
        fail("DEPENDENCY_LOCK_DRIFT")
    for name, (dependency_version, license_name) in inventory.items():
        entry = packages.get(f"node_modules/{name}")
        if (
            not isinstance(entry, dict)
            or entry.get("version") != dependency_version
            or entry.get("license") != license_name
        ):
            fail("DEPENDENCY_LOCK_DRIFT")

    production: dict[str, dict[str, str]] = {}
    for lock_path, entry in packages.items():
        if not lock_path:
            continue
        if not isinstance(entry, dict) or (
            "dev" in entry and not isinstance(entry["dev"], bool)
        ):
            fail("DEPENDENCY_LOCK_DRIFT")
        if entry.get("dev") is True:
            continue
        validate_repository_path(lock_path, "DEPENDENCY_LOCK_DRIFT")
        name = npm_package_name(lock_path)
        package_version = entry.get("version")
        package_license = entry.get("license")
        if (
            not isinstance(package_version, str)
            or not package_version
            or len(package_version) > 128
            or not isinstance(package_license, str)
            or entry.get("link") is True
        ):
            fail("DEPENDENCY_LOCK_DRIFT")
        validate_spdx_expression(package_license, "DEPENDENCY_LOCK_DRIFT")
        production[lock_path] = {
            "name": name,
            "version": package_version,
            "license": package_license,
        }
    if not production:
        fail("DEPENDENCY_LOCK_DRIFT")

    visited: set[str] = set()
    relations: set[tuple[str | None, str]] = set()
    pending: list[tuple[str, str]] = [
        ("", dependency_name) for dependency_name in sorted(expected_versions)
    ]
    while pending:
        source_path, dependency_name = pending.pop()
        target_path = resolve_npm_dependency(packages, source_path, dependency_name)
        if target_path not in production:
            fail("DEPENDENCY_LOCK_DRIFT")
        relations.add((source_path or None, target_path))
        if target_path in visited:
            continue
        visited.add(target_path)
        entry = packages[target_path]
        child_dependencies = entry.get("dependencies", {})
        if not isinstance(child_dependencies, dict):
            fail("DEPENDENCY_LOCK_DRIFT")
        for child_name, constraint in child_dependencies.items():
            if (
                not isinstance(child_name, str)
                or not child_name
                or not isinstance(constraint, str)
                or not constraint
            ):
                fail("DEPENDENCY_LOCK_DRIFT")
            pending.append((target_path, child_name))
        peer_dependencies = entry.get("peerDependencies", {})
        peer_metadata = entry.get("peerDependenciesMeta", {})
        if not isinstance(peer_dependencies, dict) or not isinstance(peer_metadata, dict):
            fail("DEPENDENCY_LOCK_DRIFT")
        for metadata_name, metadata in peer_metadata.items():
            if (
                not isinstance(metadata_name, str)
                or not isinstance(metadata, dict)
                or set(metadata) - {"optional"}
                or not isinstance(metadata.get("optional"), bool)
                or (
                    metadata_name not in peer_dependencies
                    and metadata.get("optional") is not True
                )
            ):
                fail("DEPENDENCY_LOCK_DRIFT")
        for peer_name, constraint in peer_dependencies.items():
            metadata = peer_metadata.get(peer_name, {})
            if (
                not isinstance(peer_name, str)
                or not peer_name
                or not isinstance(constraint, str)
                or not constraint
                or not isinstance(metadata, dict)
                or set(metadata) - {"optional"}
                or (
                    "optional" in metadata
                    and not isinstance(metadata["optional"], bool)
                )
            ):
                fail("DEPENDENCY_LOCK_DRIFT")
            if metadata.get("optional") is not True:
                pending.append((target_path, peer_name))
    if visited != set(production):
        fail("DEPENDENCY_LOCK_DRIFT")

    notices_path = repository_file(root, "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES_DRIFT")
    notices = notices_path.read_text(encoding="utf-8")
    discovered: dict[str, tuple[str, str]] = {}
    for line in notices.splitlines():
        match = re.fullmatch(r"- `([^`]+)` ([0-9]+\.[0-9]+\.[0-9]+) - (.+) License\.", line)
        if match is None:
            continue
        name, dependency_version, license_name = match.groups()
        if name in discovered:
            fail("THIRD_PARTY_NOTICES_DRIFT")
        discovered[name] = (dependency_version, license_name)
    if discovered != inventory:
        fail("THIRD_PARTY_NOTICES_DRIFT")

    release_manifest_path = repository_file(
        root, "services/aibc-mcp/release-manifest.json", "PRODUCT_IDENTITY_DRIFT"
    )
    release_manifest = load_json(
        release_manifest_path, MAX_POLICY_BYTES, "PRODUCT_IDENTITY_DRIFT"
    )
    if not isinstance(release_manifest, dict) or release_manifest.get("adapter_version") != version:
        fail("PRODUCT_IDENTITY_DRIFT")
    return production, relations


def validate_approval_document(
    document: Any,
    product: dict[str, Any],
    license_path: str,
    license_digest: str,
    license_spdx_expression: str,
) -> None:
    approval = require_object(
        document,
        {
            "schema_version",
            "product",
            "product_version",
            "license_file",
            "license_sha256",
            "decision",
            "approval_reference",
            "license_spdx_expression",
        },
        "LICENSE_EVIDENCE_INVALID",
    )
    expected = {
        "schema_version": "1.0",
        "product": product["name"],
        "product_version": product["version"],
        "license_file": license_path,
        "license_sha256": license_digest,
        "decision": "approved_for_redistribution",
        "license_spdx_expression": license_spdx_expression,
    }
    reference = approval.get("approval_reference")
    if (
        not isinstance(reference, str)
        or re.fullmatch(r"[A-Za-z0-9._:/#-]{1,128}", reference) is None
    ):
        fail("LICENSE_EVIDENCE_INVALID")
    expected["approval_reference"] = reference
    if approval != expected:
        fail("LICENSE_EVIDENCE_INVALID")


def validate_license(
    root: pathlib.Path, license_policy: dict[str, Any], product: dict[str, Any]
) -> bool:
    require_object(
        license_policy,
        {
            "status",
            "license_file",
            "license_sha256",
            "approval_file",
            "license_spdx_expression",
        },
    )
    status = license_policy["status"]
    if status == "missing":
        if any(
            license_policy[key] is not None
            for key in (
                "license_file",
                "license_sha256",
                "approval_file",
                "license_spdx_expression",
            )
        ):
            fail("LICENSE_EVIDENCE_INVALID")
        return False
    if status != "approved":
        fail("LICENSE_EVIDENCE_INVALID")

    license_relative = validate_repository_path(
        license_policy["license_file"], "LICENSE_EVIDENCE_INVALID"
    )
    approval_relative = validate_repository_path(
        license_policy["approval_file"], "LICENSE_EVIDENCE_INVALID"
    )
    if license_relative == approval_relative:
        fail("LICENSE_EVIDENCE_INVALID")
    expected_digest = require_string(license_policy["license_sha256"], "LICENSE_EVIDENCE_INVALID")
    if SHA256_PATTERN.fullmatch(expected_digest) is None:
        fail("LICENSE_EVIDENCE_INVALID")
    license_file = repository_file(root, license_relative, "LICENSE_EVIDENCE_INVALID")
    if sha256_file(license_file) != expected_digest:
        fail("LICENSE_EVIDENCE_INVALID")
    approval_file = repository_file(root, approval_relative, "LICENSE_EVIDENCE_INVALID")
    approval = load_json(approval_file, MAX_POLICY_BYTES, "LICENSE_EVIDENCE_INVALID")
    license_spdx_expression = require_string(
        license_policy["license_spdx_expression"], "LICENSE_EVIDENCE_INVALID"
    )
    validate_spdx_expression(license_spdx_expression, "LICENSE_EVIDENCE_INVALID")
    validate_approval_document(
        approval,
        product,
        license_relative,
        expected_digest,
        license_spdx_expression,
    )
    return True


def spdx_package_id(name: str) -> str:
    normalized = re.sub(r"[^A-Za-z0-9.-]+", "-", name).strip("-")
    return f"SPDXRef-Package-{normalized}"


def validate_spdx_package(
    package: Any,
    expected_name: str,
    expected_version: str,
    expected_license: str,
    expected_id: str,
    expected_comment: str | None = None,
) -> str:
    if not isinstance(package, dict):
        fail("SBOM_EVIDENCE_INVALID")
    required = {
        "name",
        "SPDXID",
        "versionInfo",
        "downloadLocation",
        "filesAnalyzed",
        "licenseDeclared",
        "licenseConcluded",
    }
    if not required.issubset(package):
        fail("SBOM_EVIDENCE_INVALID")
    if (
        package["name"] != expected_name
        or package["SPDXID"] != expected_id
        or package["versionInfo"] != expected_version
        or package["downloadLocation"] != "NOASSERTION"
        or package["filesAnalyzed"] is not False
        or package["licenseDeclared"] != expected_license
        or package["licenseConcluded"] != expected_license
        or (
            expected_comment is not None
            and package.get("comment") != expected_comment
        )
    ):
        fail("SBOM_EVIDENCE_INVALID")
    validate_spdx_expression(expected_license, "SBOM_EVIDENCE_INVALID")
    return expected_id


def validate_spdx_document(
    document: Any,
    policy: dict[str, Any],
    source_digest: str,
    contract_digest: str,
    production_packages: dict[str, dict[str, str]],
    dependency_relations: set[tuple[str | None, str]],
) -> None:
    if not isinstance(document, dict):
        fail("SBOM_EVIDENCE_INVALID")
    required = {
        "spdxVersion",
        "dataLicense",
        "SPDXID",
        "name",
        "documentNamespace",
        "creationInfo",
        "packages",
        "relationships",
        "comment",
    }
    product = policy["product"]
    if (
        not required.issubset(document)
        or document["spdxVersion"] != "SPDX-2.3"
        or document["dataLicense"] != "CC0-1.0"
        or document["SPDXID"] != "SPDXRef-DOCUMENT"
        or document["name"] != f"aibc-{product['version']}"
        or document["documentNamespace"]
        != f"https://spdx.aibc.invalid/aibc-{product['version']}/{source_digest}"
        or document["comment"]
        != (
            f"AIBC source inputs SHA-256: {source_digest}; "
            f"policy contract SHA-256: {contract_digest}"
        )
    ):
        fail("SBOM_EVIDENCE_INVALID")
    creation = document["creationInfo"]
    created = creation.get("created") if isinstance(creation, dict) else None
    if (
        not isinstance(creation, dict)
        or not isinstance(created, str)
        or re.fullmatch(
            r"[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z",
            created,
        )
        is None
        or not isinstance(creation.get("creators"), list)
        or not creation["creators"]
        or not all(
            isinstance(creator, str) and creator.startswith("Tool: ")
            for creator in creation["creators"]
        )
    ):
        fail("SBOM_EVIDENCE_INVALID")

    packages = document["packages"]
    if not isinstance(packages, list):
        fail("SBOM_EVIDENCE_INVALID")
    packages_by_id: dict[str, Any] = {}
    for package in packages:
        if (
            not isinstance(package, dict)
            or not isinstance(package.get("name"), str)
            or not isinstance(package.get("SPDXID"), str)
        ):
            fail("SBOM_EVIDENCE_INVALID")
        if package["SPDXID"] in packages_by_id:
            fail("SBOM_EVIDENCE_INVALID")
        packages_by_id[package["SPDXID"]] = package

    license_expression = policy["license"]["license_spdx_expression"]
    if not isinstance(license_expression, str):
        fail("SBOM_EVIDENCE_INVALID")
    license_references = validate_spdx_expression(
        license_expression, "SBOM_EVIDENCE_INVALID"
    )
    aibc_expected_id = spdx_package_id("aibc")
    aibc_id = validate_spdx_package(
        packages_by_id.get(aibc_expected_id),
        "aibc",
        product["version"],
        license_expression,
        aibc_expected_id,
    )
    dependency_ids: dict[str, str] = {}
    for lock_path, dependency in sorted(production_packages.items()):
        expected_id = npm_spdx_package_id(lock_path, dependency["name"])
        dependency_ids[lock_path] = validate_spdx_package(
            packages_by_id.get(expected_id),
            dependency["name"],
            dependency["version"],
            dependency["license"],
            expected_id,
            f"npm lock path: {lock_path}",
        )
        license_references |= validate_spdx_expression(
            dependency["license"], "SBOM_EVIDENCE_INVALID"
        )
    if set(packages_by_id) != {aibc_id, *dependency_ids.values()}:
        fail("SBOM_EVIDENCE_INVALID")

    extracted = document.get("hasExtractedLicensingInfos", [])
    if not isinstance(extracted, list):
        fail("SBOM_EVIDENCE_INVALID")
    extracted_ids: set[str] = set()
    for item in extracted:
        if not isinstance(item, dict):
            fail("SBOM_EVIDENCE_INVALID")
        license_id = item.get("licenseId")
        text = item.get("extractedText")
        if (
            not isinstance(license_id, str)
            or not license_id.startswith("LicenseRef-")
            or not isinstance(text, str)
            or not text.strip()
            or text in {"NONE", "NOASSERTION"}
            or len(text.encode("utf-8")) > MAX_POLICY_BYTES
            or license_id in extracted_ids
        ):
            fail("SBOM_EVIDENCE_INVALID")
        extracted_ids.add(license_id)
    if extracted_ids != license_references:
        fail("SBOM_EVIDENCE_INVALID")

    relationships = document["relationships"]
    if not isinstance(relationships, list):
        fail("SBOM_EVIDENCE_INVALID")
    relation_set: set[tuple[str, str, str]] = set()
    for relation in relationships:
        if not isinstance(relation, dict):
            fail("SBOM_EVIDENCE_INVALID")
        values = (
            relation.get("spdxElementId"),
            relation.get("relationshipType"),
            relation.get("relatedSpdxElement"),
        )
        if not all(isinstance(value, str) for value in values):
            fail("SBOM_EVIDENCE_INVALID")
        relation_set.add(values)
    expected_relations = {("SPDXRef-DOCUMENT", "DESCRIBES", aibc_id)}
    expected_relations |= {
        (
            aibc_id if source_path is None else dependency_ids[source_path],
            "DEPENDS_ON",
            dependency_ids[target_path],
        )
        for source_path, target_path in dependency_relations
    }
    if relation_set != expected_relations:
        fail("SBOM_EVIDENCE_INVALID")


def validate_sbom(
    root: pathlib.Path, policy: dict[str, Any], product: dict[str, Any]
) -> tuple[bool, str, str]:
    sbom = policy["sbom"]
    require_object(
        sbom,
        {
            "status",
            "format",
            "artifact_file",
            "artifact_sha256",
            "inputs",
            "native_production_dependencies",
            "mcp_direct_dependencies",
        },
    )
    if sbom["format"] != "spdx-json-2.3":
        fail("SBOM_EVIDENCE_INVALID")
    inputs = unique_strings(
        sbom["inputs"], "SBOM_INPUT_INVALID", repository_paths=True
    )
    if not inputs or inputs != sorted(inputs):
        fail("SBOM_INPUT_INVALID")
    for path in inputs:
        repository_file(root, path, "SBOM_INPUT_INVALID")
    production_packages, dependency_relations = validate_dependencies(
        root, sbom, product["version"]
    )
    source_digest = source_inputs_sha256(root, inputs)
    contract_digest = policy_contract_sha256(policy)

    status = sbom["status"]
    if status == "not_generated":
        if sbom["artifact_file"] is not None or sbom["artifact_sha256"] is not None:
            fail("SBOM_EVIDENCE_INVALID")
        return False, source_digest, contract_digest
    if status != "generated":
        fail("SBOM_EVIDENCE_INVALID")
    artifact_relative = validate_repository_path(
        sbom["artifact_file"], "SBOM_EVIDENCE_INVALID"
    )
    expected_digest = require_string(sbom["artifact_sha256"], "SBOM_EVIDENCE_INVALID")
    if SHA256_PATTERN.fullmatch(expected_digest) is None:
        fail("SBOM_EVIDENCE_INVALID")
    artifact = repository_file(root, artifact_relative, "SBOM_EVIDENCE_INVALID")
    document, artifact_digest = load_external_json_snapshot(
        artifact, MAX_EVIDENCE_BYTES, "SBOM_EVIDENCE_INVALID"
    )
    if artifact_digest != expected_digest:
        fail("SBOM_EVIDENCE_INVALID")
    validate_spdx_document(
        document,
        policy,
        source_digest,
        contract_digest,
        production_packages,
        dependency_relations,
    )
    return True, source_digest, contract_digest


def validate_evidence_document(
    root: pathlib.Path,
    gate_name: str,
    gate: dict[str, Any],
    product: dict[str, Any],
    source_digest: str,
    contract_digest: str,
    profile_id: str | None,
    install_manifest_digest: str | None,
) -> bool:
    require_object(gate, {"status", "artifact_file", "artifact_sha256"})
    pending_status, verified_status, _ = GLOBAL_GATES[gate_name]
    require_optional_path_pair(
        gate, pending_status, verified_status, "RELEASE_EVIDENCE_INVALID"
    )
    if gate["status"] == pending_status:
        return False
    if profile_id is None or install_manifest_digest is None:
        fail("RELEASE_EVIDENCE_INVALID")
    relative = validate_repository_path(gate["artifact_file"], "RELEASE_EVIDENCE_INVALID")
    artifact = repository_file(root, relative, "RELEASE_EVIDENCE_INVALID")
    document, artifact_digest = load_external_json_snapshot(
        artifact, MAX_POLICY_BYTES, "RELEASE_EVIDENCE_INVALID"
    )
    if artifact_digest != gate["artifact_sha256"]:
        fail("RELEASE_EVIDENCE_INVALID")
    expected = {
        "schema_version": "1.0",
        "kind": EVIDENCE_KINDS[gate_name],
        "product": product["name"],
        "product_version": product["version"],
        "profile": profile_id,
        "source_inputs_sha256": source_digest,
        "policy_contract_sha256": contract_digest,
        "install_manifest_sha256": install_manifest_digest,
        "subject_sha256": install_manifest_digest,
        "result": "passed",
    }
    if document != expected:
        fail("RELEASE_EVIDENCE_INVALID")
    return True


def validate_source_manifest(
    root: pathlib.Path, path: pathlib.Path, product: dict[str, Any]
) -> dict[str, Any]:
    document, _ = load_external_json_snapshot(
        path, MAX_POLICY_BYTES, "SOURCE_REVISION_EVIDENCE_INVALID"
    )
    document = require_object(
        document,
        {
            "schema_version",
            "kind",
            "product",
            "product_version",
            "vcs",
            "object_format",
            "revision",
            "tree",
            "tracked_files_count",
            "tracked_files_digest_contract",
            "tracked_files_sha256",
        },
        "SOURCE_REVISION_EVIDENCE_INVALID",
    )
    try:
        expected = collect_source_state(root, product["version"])
    except SourceManifestError:
        fail("SOURCE_REVISION_EVIDENCE_INVALID")
    if document != expected:
        fail("SOURCE_REVISION_EVIDENCE_INVALID")
    return document


def validate_external_evidence(
    path: pathlib.Path,
    gate_name: str,
    product: dict[str, Any],
    source_state: dict[str, Any],
    source_digest: str,
    contract_digest: str,
    manifest_set_digest: str,
) -> None:
    document, _ = load_external_json_snapshot(
        path, MAX_POLICY_BYTES, "RELEASE_EVIDENCE_INVALID"
    )
    expected = {
        "schema_version": "1.0",
        "kind": EVIDENCE_KINDS[gate_name],
        "product": product["name"],
        "product_version": product["version"],
        "source_revision": source_state["revision"],
        "source_tree": source_state["tree"],
        "source_index_digest_contract": source_state[
            "tracked_files_digest_contract"
        ],
        "source_index_sha256": source_state["tracked_files_sha256"],
        "source_inputs_sha256": source_digest,
        "policy_contract_sha256": contract_digest,
        "manifest_set_digest_contract": "aibc-profile-manifest-set-v1-sha256",
        "manifest_set_sha256": manifest_set_digest,
        "subject_sha256": manifest_set_digest,
        "result": "passed",
    }
    if document != expected:
        fail("RELEASE_EVIDENCE_INVALID")


def validate_profiles(policy: dict[str, Any]) -> list[dict[str, Any]]:
    common_required = unique_strings(
        policy["common_required_paths"], "POLICY_SCHEMA_INVALID", repository_paths=True
    )
    common_forbidden = unique_strings(
        policy["common_forbidden_prefixes"], "POLICY_SCHEMA_INVALID", prefixes=True
    )
    if (
        frozenset(common_required) != EXPECTED_COMMON_REQUIRED_PATHS
        or frozenset(common_forbidden) != EXPECTED_COMMON_FORBIDDEN_PREFIXES
    ):
        fail("POLICY_SCHEMA_INVALID")

    profiles = require_list(policy["profiles"])
    if len(profiles) != len(EXPECTED_PROFILES):
        fail("POLICY_SCHEMA_INVALID")
    result: list[dict[str, Any]] = []
    ids: list[str] = []
    for item in profiles:
        profile = require_object(
            item,
            {
                "id",
                "platform",
                "architecture",
                "toolchain",
                "runtime",
                "required_paths",
                "required_symlinks",
                "forbidden_paths",
            },
        )
        profile_id = require_string(profile["id"])
        ids.append(profile_id)
        expected_identity = EXPECTED_PROFILES.get(profile_id)
        if expected_identity is None or (
            profile["platform"], profile["architecture"], profile["toolchain"]
        ) != expected_identity:
            fail("POLICY_SCHEMA_INVALID")
        required = unique_strings(
            profile["required_paths"], "POLICY_SCHEMA_INVALID", repository_paths=True
        )
        forbidden = unique_strings(
            profile["forbidden_paths"], "POLICY_SCHEMA_INVALID", repository_paths=True
        )
        if (
            frozenset(required) != EXPECTED_PROFILE_PATHS[profile_id]
            or frozenset(forbidden) != EXPECTED_FORBIDDEN_PATHS[profile_id]
            or set(required) & set(forbidden)
        ):
            fail("POLICY_SCHEMA_INVALID")
        symlinks: dict[str, str] = {}
        for item in require_list(profile["required_symlinks"]):
            symlink = require_object(item, {"path", "target"})
            path = validate_repository_path(symlink["path"], "POLICY_SCHEMA_INVALID")
            target = validate_repository_path(symlink["target"], "POLICY_SCHEMA_INVALID")
            if path in symlinks or path not in set(required):
                fail("POLICY_SCHEMA_INVALID")
            symlinks[path] = target
        if symlinks != EXPECTED_REQUIRED_SYMLINKS[profile_id]:
            fail("POLICY_SCHEMA_INVALID")

        runtime = require_object(
            profile["runtime"],
            {
                "ownership",
                "status",
                "external_prerequisites",
                "unresolved_dependencies",
                "blocker_code",
            },
        )
        external = unique_strings(runtime["external_prerequisites"], "POLICY_SCHEMA_INVALID")
        unresolved = unique_strings(runtime["unresolved_dependencies"], "POLICY_SCHEMA_INVALID")
        if runtime != EXPECTED_RUNTIME_POLICIES[profile_id]:
            fail("POLICY_SCHEMA_INVALID")
        if runtime["status"] == "documented":
            if runtime["ownership"] != "system_prerequisite" or unresolved or runtime["blocker_code"] is not None:
                fail("POLICY_SCHEMA_INVALID")
        elif runtime["status"] == "unresolved":
            blocker = runtime["blocker_code"]
            if (
                not unresolved
                or not isinstance(blocker, str)
                or BLOCKER_PATTERN.fullmatch(blocker) is None
            ):
                fail("POLICY_SCHEMA_INVALID")
        else:
            fail("POLICY_SCHEMA_INVALID")
        result.append(profile)
    if ids != sorted(EXPECTED_PROFILES) or len(set(ids)) != len(ids):
        fail("POLICY_SCHEMA_INVALID")
    return result


def safe_manifest_target(value: Any) -> str:
    return validate_repository_path(value, "INSTALL_MANIFEST_INVALID")


def validate_manifest(
    path: pathlib.Path,
    product: dict[str, Any],
    profile: dict[str, Any],
    common_required: list[str],
    common_forbidden: list[str],
) -> tuple[list[dict[str, str]], str]:
    manifest, manifest_digest = load_external_json_snapshot(
        path, MAX_EVIDENCE_BYTES, "INSTALL_MANIFEST_INVALID"
    )
    manifest = require_object(
        manifest,
        {"schema_version", "product", "product_version", "files"},
        "INSTALL_MANIFEST_INVALID",
    )
    blockers: list[dict[str, str]] = []
    scope = profile["id"]
    if manifest["schema_version"] != "1.0":
        fail("INSTALL_MANIFEST_INVALID")
    if manifest["product"] != product["name"]:
        blockers.append({"code": "PACKAGE_PRODUCT_MISMATCH", "scope": scope})
    if manifest["product_version"] != product["version"]:
        blockers.append({"code": "PACKAGE_VERSION_MISMATCH", "scope": scope})

    files = require_list(manifest["files"], "INSTALL_MANIFEST_INVALID")
    if len(files) > MAX_MANIFEST_ENTRIES:
        fail("INSTALL_MANIFEST_INVALID")
    paths: list[str] = []
    entries_by_path: dict[str, dict[str, Any]] = {}
    for item in files:
        if not isinstance(item, dict) or item.get("type") not in ("file", "symlink"):
            fail("INSTALL_MANIFEST_INVALID")
        if item["type"] == "file":
            entry = require_object(
                item, {"path", "type", "size", "sha256"}, "INSTALL_MANIFEST_INVALID"
            )
            if (
                not isinstance(entry["size"], int)
                or isinstance(entry["size"], bool)
                or entry["size"] < 0
                or not isinstance(entry["sha256"], str)
                or SHA256_PATTERN.fullmatch(entry["sha256"]) is None
                or (entry["size"] > 0 and entry["sha256"] == hashlib.sha256(b"").hexdigest())
            ):
                fail("INSTALL_MANIFEST_INVALID")
        else:
            entry = require_object(
                item, {"path", "type", "target"}, "INSTALL_MANIFEST_INVALID"
            )
            safe_manifest_target(entry["target"])
        entry_path = validate_repository_path(entry["path"], "INSTALL_MANIFEST_INVALID")
        paths.append(entry_path)
        entries_by_path[entry_path] = entry
    if len(set(paths)) != len(paths) or paths != sorted(paths):
        fail("INSTALL_MANIFEST_INVALID")

    casefold = profile["platform"] == "windows"
    normalized = {entry.casefold() if casefold else entry for entry in paths}
    if len(normalized) != len(paths):
        fail("INSTALL_MANIFEST_INVALID")
    normalized_entries = {
        (path.casefold() if casefold else path): entry
        for path, entry in entries_by_path.items()
    }
    for required in common_required + profile["required_paths"]:
        candidate = required.casefold() if casefold else required
        if candidate not in normalized:
            blockers.append({"code": "PACKAGE_REQUIRED_PATH_MISSING", "scope": scope})
            break
    required_symlinks = {
        item["path"]: item["target"] for item in profile["required_symlinks"]
    }
    for required in common_required + profile["required_paths"]:
        lookup = required.casefold() if casefold else required
        entry = normalized_entries.get(lookup)
        if entry is None:
            continue
        if required in required_symlinks:
            if entry.get("type") != "symlink" or entry.get("target") != required_symlinks[required]:
                blockers.append({"code": "PACKAGE_REQUIRED_TYPE_MISMATCH", "scope": scope})
                break
        elif entry.get("type") != "file" or entry.get("size", 0) <= 0:
            blockers.append({"code": "PACKAGE_REQUIRED_TYPE_MISMATCH", "scope": scope})
            break
    for forbidden in profile["forbidden_paths"]:
        candidate = forbidden.casefold() if casefold else forbidden
        if candidate in normalized:
            blockers.append({"code": "PACKAGE_FORBIDDEN_PATH_PRESENT", "scope": scope})
            break
    for prefix in common_forbidden:
        candidate = prefix.casefold() if casefold else prefix
        if any(path_value.startswith(candidate) for path_value in normalized):
            blockers.append({"code": "PACKAGE_FORBIDDEN_PREFIX_PRESENT", "scope": scope})
            break
    return blockers, manifest_digest


def validate_policy(root: pathlib.Path, policy_path: pathlib.Path) -> tuple[dict[str, Any], list[dict[str, Any]]]:
    policy = load_json(policy_path, MAX_POLICY_BYTES, "POLICY_JSON_INVALID")
    policy = require_object(
        policy,
        {
            "$schema",
            "schema_version",
            "product",
            "license",
            "sbom",
            "evidence",
            "common_required_paths",
            "common_forbidden_prefixes",
            "profiles",
        },
    )
    if policy["$schema"] != "../schemas/release/release-policy.v1.schema.json" or policy["schema_version"] != "1.0":
        fail("POLICY_SCHEMA_INVALID")
    product = require_object(policy["product"], {"name", "version", "abi_version"})
    validate_product(root, product)
    profiles = validate_profiles(policy)
    return policy, profiles


def error_result(code: str, promotion_mode: bool) -> dict[str, Any]:
    result = {
        "schema_version": "1.1" if promotion_mode else "1.0",
        "status": "error",
        "product": None,
        "blockers": [],
        "license": None,
        "sbom": None,
        "profiles": [],
        "error_code": code,
    }
    if promotion_mode:
        result.update({"source": None, "manifest_set": None, "evidence": None})
    return result


def readiness_result(
    root: pathlib.Path,
    policy: dict[str, Any],
    profiles: list[dict[str, Any]],
    manifest_path: pathlib.Path | None,
    profile_id: str | None,
    source_manifest_path: pathlib.Path | None,
    profile_manifests: dict[str, pathlib.Path],
    external_evidence: dict[str, pathlib.Path],
    promotion_mode: bool,
) -> dict[str, Any]:
    product = policy["product"]
    blockers: list[dict[str, str]] = []

    selected: dict[str, Any] | None = None
    if profile_id is not None:
        selected = next((profile for profile in profiles if profile["id"] == profile_id), None)
        if selected is None:
            fail("UNKNOWN_PROFILE")
    if (manifest_path is None) != (selected is None):
        fail("INVALID_ARGUMENTS")
    if manifest_path is not None and profile_manifests:
        fail("INVALID_ARGUMENTS")

    source_state: dict[str, Any] | None = None
    if source_manifest_path is not None:
        source_state = validate_source_manifest(root, source_manifest_path, product)
    elif promotion_mode:
        blockers.append({"code": "SOURCE_REVISION_EVIDENCE_MISSING", "scope": "global"})

    license_approved = validate_license(root, policy["license"], product)
    if not license_approved:
        blockers.append({"code": "FIRST_PARTY_LICENSE_APPROVAL_MISSING", "scope": "global"})
    if license_approved:
        required_license_inputs = {
            policy["license"]["license_file"],
            policy["license"]["approval_file"],
        }
        if not required_license_inputs.issubset(set(policy["sbom"]["inputs"])):
            fail("SBOM_INPUT_INVALID")
    sbom_generated, source_digest, contract_digest = validate_sbom(root, policy, product)
    if not sbom_generated:
        blockers.append({"code": "SBOM_NOT_GENERATED", "scope": "global"})

    package_blockers: list[dict[str, str]] = []
    install_manifest_digest: str | None = None
    manifest_set_digest: str | None = None
    manifest_records: list[dict[str, str]] = []
    checked_profile_ids: set[str] = set()
    if profile_manifests:
        expected_ids = {profile["id"] for profile in profiles}
        if set(profile_manifests) != expected_ids:
            fail("PROFILE_MANIFEST_SET_INVALID")
        for profile in profiles:
            aggregate_path = profile_manifests[profile["id"]]
            profile_blockers, manifest_digest = validate_manifest(
                aggregate_path,
                product,
                profile,
                policy["common_required_paths"],
                policy["common_forbidden_prefixes"],
            )
            package_blockers.extend(profile_blockers)
            manifest_records.append(
                {
                    "profile": profile["id"],
                    "sha256": manifest_digest,
                }
            )
            checked_profile_ids.add(profile["id"])
        manifest_records.sort(key=lambda item: item["profile"])
        manifest_set_digest = manifest_set_sha256(product, manifest_records)
        blockers.extend(package_blockers)
        if promotion_mode:
            blockers.append(
                {"code": "PACKAGE_CONTENT_ATTESTATION_MISSING", "scope": "global"}
            )
    elif manifest_path is None:
        blockers.append({"code": "PACKAGE_CONTENT_NOT_CHECKED", "scope": "global"})
    else:
        package_blockers, install_manifest_digest = validate_manifest(
            manifest_path,
            product,
            selected,
            policy["common_required_paths"],
            policy["common_forbidden_prefixes"],
        )
        package_blockers.extend(
            {
                "code": "PACKAGE_CONTENT_NOT_CHECKED",
                "scope": profile["id"],
            }
            for profile in profiles
            if profile["id"] != selected["id"]
        )
        blockers.extend(package_blockers)
        manifest_records.append(
            {"profile": selected["id"], "sha256": install_manifest_digest}
        )
        checked_profile_ids.add(selected["id"])

    evidence = require_object(
        policy["evidence"], {"remote_ci", "reproducibility", "signature", "provenance"}
    )
    evidence_results: dict[str, str] = {}
    for gate_name in sorted(GLOBAL_GATES):
        gate = require_object(
            evidence[gate_name], {"status", "artifact_file", "artifact_sha256"}
        )
        verified = False
        if gate_name in external_evidence:
            pending_status, _, _ = GLOBAL_GATES[gate_name]
            require_optional_path_pair(
                gate,
                pending_status,
                GLOBAL_GATES[gate_name][1],
                "RELEASE_EVIDENCE_INVALID",
            )
            if (
                gate["status"] != pending_status
                or source_state is None
                or manifest_set_digest is None
            ):
                fail("RELEASE_EVIDENCE_INVALID")
            validate_external_evidence(
                external_evidence[gate_name],
                gate_name,
                product,
                source_state,
                source_digest,
                contract_digest,
                manifest_set_digest,
            )
            evidence_results[gate_name] = "provided_untrusted"
        else:
            if promotion_mode and gate["status"] != GLOBAL_GATES[gate_name][0]:
                fail("RELEASE_EVIDENCE_INVALID")
            verified = validate_evidence_document(
                root,
                gate_name,
                gate,
                product,
                source_digest,
                contract_digest,
                profile_id,
                install_manifest_digest,
            )
            evidence_results[gate_name] = "verified" if verified else "missing"
        if not verified:
            blockers.append({"code": GLOBAL_GATES[gate_name][2], "scope": "global"})

    for profile in profiles:
        runtime = profile["runtime"]
        if runtime["status"] == "unresolved":
            blockers.append({"code": runtime["blocker_code"], "scope": profile["id"]})

    blockers.sort(key=lambda item: (item["scope"], item["code"]))
    profile_results: list[dict[str, Any]] = []
    global_blocked = any(item["scope"] == "global" for item in blockers)
    for profile in profiles:
        checked = profile["id"] in checked_profile_ids
        package_valid = checked and not any(
            item["scope"] == profile["id"] and item["code"].startswith("PACKAGE_")
            for item in package_blockers
        )
        profile_blocked = global_blocked or any(
            item["scope"] == profile["id"] for item in blockers
        )
        profile_results.append(
            {
                "id": profile["id"],
                "status": "blocked" if profile_blocked else "ready",
                "content_checked": checked,
                "content_valid": package_valid,
            }
        )

    result = {
        "schema_version": "1.1" if promotion_mode else "1.0",
        "status": "blocked" if blockers else "ready",
        "product": product,
        "blockers": blockers,
        "license": {"status": policy["license"]["status"]},
        "sbom": {
            "status": policy["sbom"]["status"],
            "input_count": len(policy["sbom"]["inputs"]),
            "direct_dependency_count": len(policy["sbom"]["mcp_direct_dependencies"]),
        },
        "profiles": profile_results,
        "error_code": None,
    }
    if promotion_mode:
        result.update(
            {
                "source": {
                    "status": "verified" if source_state is not None else "missing",
                    "revision": source_state["revision"] if source_state is not None else None,
                    "tree": source_state["tree"] if source_state is not None else None,
                    "tracked_files_count": (
                        source_state["tracked_files_count"] if source_state is not None else None
                    ),
                    "tracked_files_digest_contract": (
                        source_state["tracked_files_digest_contract"]
                        if source_state is not None
                        else None
                    ),
                    "tracked_files_sha256": (
                        source_state["tracked_files_sha256"] if source_state is not None else None
                    ),
                },
                "manifest_set": {
                    "status": (
                        "complete"
                        if manifest_set_digest is not None
                        else "partial"
                        if manifest_path is not None
                        else "not_supplied"
                    ),
                    "trust": (
                        "provided_untrusted" if manifest_records else "none"
                    ),
                    "profile_count": len(checked_profile_ids),
                    "digest_contract": "aibc-profile-manifest-set-v1-sha256",
                    "sha256": manifest_set_digest,
                    "policy_contract_sha256": contract_digest,
                    "profiles": manifest_records,
                },
                "evidence": evidence_results,
            }
        )
    return result


def reject_windows_namespace(value: str, code: str) -> None:
    if not isinstance(value, str) or not value or "\0" in value:
        fail(code)
    normalized = value.replace("/", "\\")
    drive = pathlib.PureWindowsPath(value).drive
    if normalized.startswith(("\\\\?\\", "\\\\.\\", "\\??\\", "\\\\??\\")) or drive.startswith("\\\\"):
        fail(code)
    remainder = normalized[len(drive) :]
    if ":" in remainder:
        fail(code)
    for component in remainder.split("\\"):
        if not component:
            continue
        if component in (".", ".."):
            continue
        if component.rstrip(" .") != component:
            fail(code)
        if component.split(".", 1)[0].casefold() in WINDOWS_RESERVED_NAMES:
            fail(code)


def checked_existing_path(
    value: str, code: str, *, directory: bool
) -> pathlib.Path:
    reject_windows_namespace(value, code)
    path = pathlib.Path(os.path.abspath(value))
    parts = path.parts
    if not parts:
        fail(code)
    current = pathlib.Path(parts[0])
    for index, part in enumerate(parts):
        if index > 0:
            current = current / part
        try:
            metadata = current.lstat()
        except OSError:
            fail(code)
        if current.is_symlink() or is_windows_reparse(metadata):
            fail(code)
        if index < len(parts) - 1 and not stat.S_ISDIR(metadata.st_mode):
            fail(code)
    metadata = path.lstat()
    if directory:
        if not stat.S_ISDIR(metadata.st_mode):
            fail(code)
    elif not stat.S_ISREG(metadata.st_mode):
        fail(code)
    return path.resolve(strict=True)


def requested_root(value: str) -> pathlib.Path:
    return checked_existing_path(value, "UNSAFE_ROOT", directory=True)


def policy_path_within_root(root: pathlib.Path, value: str) -> pathlib.Path:
    reject_windows_namespace(value, "UNSAFE_POLICY_PATH")
    path = pathlib.Path(os.path.abspath(value))
    try:
        relative = path.relative_to(root).as_posix()
    except ValueError:
        fail("UNSAFE_POLICY_PATH")
    repository_file(root, relative, "UNSAFE_POLICY_PATH")
    return path


def manifest_path(value: str, code: str = "INSTALL_MANIFEST_INVALID") -> pathlib.Path:
    return checked_existing_path(value, code, directory=False)


def assigned_paths(
    values: list[str], allowed: set[str], code: str, path_code: str
) -> dict[str, pathlib.Path]:
    result: dict[str, pathlib.Path] = {}
    for value in values:
        if not isinstance(value, str) or "=" not in value:
            fail(code)
        name, path_text = value.split("=", 1)
        if name not in allowed or name in result or not path_text:
            fail(code)
        result[name] = manifest_path(path_text, path_code)
    return result


def emit(document: dict[str, Any]) -> None:
    sys.stdout.write(json.dumps(document, ensure_ascii=True, sort_keys=True, separators=(",", ":")) + "\n")
    sys.stdout.flush()


def main() -> int:
    parser = StrictArgumentParser(add_help=False)
    parser.add_argument("--root", required=True)
    parser.add_argument("--policy", required=True)
    parser.add_argument("--install-manifest")
    parser.add_argument("--profile")
    parser.add_argument("--source-manifest")
    parser.add_argument("--profile-manifest", action="append", default=[])
    parser.add_argument("--evidence", action="append", default=[])
    promotion_mode = any(
        argument == option or argument.startswith(option + "=")
        for argument in sys.argv[1:]
        for option in ("--source-manifest", "--profile-manifest", "--evidence")
    )
    try:
        args = parser.parse_args()
        root = requested_root(args.root)
        policy_path = policy_path_within_root(root, args.policy)
        policy, profiles = validate_policy(root, policy_path)
        install_manifest = manifest_path(args.install_manifest) if args.install_manifest else None
        source_manifest = (
            manifest_path(args.source_manifest, "SOURCE_REVISION_EVIDENCE_INVALID")
            if args.source_manifest
            else None
        )
        profile_manifests = assigned_paths(
            args.profile_manifest,
            set(EXPECTED_PROFILES),
            "PROFILE_MANIFEST_SET_INVALID",
            "INSTALL_MANIFEST_INVALID",
        )
        external_evidence = assigned_paths(
            args.evidence,
            set(GLOBAL_GATES),
            "RELEASE_EVIDENCE_INVALID",
            "RELEASE_EVIDENCE_INVALID",
        )
        if (
            (profile_manifests and (install_manifest is not None or args.profile is not None))
            or (external_evidence and (source_manifest is None or not profile_manifests))
        ):
            fail("INVALID_ARGUMENTS")
        result = readiness_result(
            root,
            policy,
            profiles,
            install_manifest,
            args.profile,
            source_manifest,
            profile_manifests,
            external_evidence,
            promotion_mode,
        )
        emit(result)
        return 0 if result["status"] == "ready" else 2
    except ReadinessError as error:
        emit(error_result(error.code, promotion_mode))
        return 1
    except (OSError, UnicodeError, ValueError, TypeError, RecursionError):
        emit(error_result("READINESS_CHECK_FAILED", promotion_mode))
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
