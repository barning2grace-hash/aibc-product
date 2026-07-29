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


EXPECTED_REPOSITORY = "barning2grace-hash/aibc-product"
EXPECTED_WORKFLOW_REF = (
    "barning2grace-hash/aibc-product/.github/workflows/"
    "promotion-evidence.yml@refs/heads/main"
)
EXPECTED_GIT_REF = "refs/heads/main"
EXPECTED_ENVIRONMENT = "release"
EXPECTED_PROFILES = (
    "linux-x86_64",
    "windows-mingw-x86_64",
    "windows-msvc-x86_64",
)
SOURCE_KEYS = {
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
}
READINESS_KEYS = {
    "schema_version",
    "product",
    "product_version",
    "status",
    "blockers",
    "dependencies",
    "license",
    "sbom",
    "profiles",
    "error_code",
    "source",
    "manifest_set",
    "evidence",
}
MANIFEST_KEYS = {"schema_version", "product", "product_version", "files"}
MANIFEST_SET_KEYS = {
    "status",
    "trust",
    "profile_count",
    "digest_contract",
    "sha256",
    "policy_contract_sha256",
    "profiles",
}
SHA256_PATTERN = re.compile(r"[0-9a-f]{64}")
SHA1_PATTERN = re.compile(r"[0-9a-f]{40}")
DECIMAL_PATTERN = re.compile(r"[1-9][0-9]{0,19}")
FILE_ATTRIBUTE_REPARSE_POINT = 0x0400
MAX_SOURCE_BYTES = 1024 * 1024
MAX_READINESS_BYTES = 2 * 1024 * 1024
MAX_MANIFEST_BYTES = 16 * 1024 * 1024


class CollectionError(RuntimeError):
    pass


class StrictArgumentParser(argparse.ArgumentParser):
    def error(self, message: str) -> None:
        raise CollectionError("INVALID_ARGUMENTS")


def fail(code: str) -> None:
    raise CollectionError(code)


def is_windows_reparse(metadata: os.stat_result) -> bool:
    return os.name == "nt" and bool(
        getattr(metadata, "st_file_attributes", 0) & FILE_ATTRIBUTE_REPARSE_POINT
    )


def reject_windows_namespace(value: str) -> None:
    normalized = value.replace("/", "\\")
    drive = pathlib.PureWindowsPath(value).drive
    if normalized.startswith(("\\\\?\\", "\\\\.\\", "\\??\\", "\\\\??\\")):
        fail("UNSAFE_PATH")
    if drive.startswith("\\\\"):
        fail("UNSAFE_PATH")
    if ":" in normalized[len(drive) :]:
        fail("UNSAFE_PATH")


def checked_input_path(value: str) -> pathlib.Path:
    if not value or "\0" in value or not os.path.isabs(value):
        fail("UNSAFE_PATH")
    reject_windows_namespace(value)
    path = pathlib.Path(os.path.abspath(value))
    checked_directory_chain(path.parent, "UNSAFE_PATH")
    try:
        metadata = path.lstat()
    except OSError as error:
        raise CollectionError("UNSAFE_PATH") from error
    if path.is_symlink() or is_windows_reparse(metadata) or not stat.S_ISREG(metadata.st_mode):
        fail("UNSAFE_PATH")
    return path


def checked_output_path(value: str) -> pathlib.Path:
    if not value or "\0" in value or not os.path.isabs(value):
        fail("UNSAFE_OUTPUT")
    reject_windows_namespace(value)
    path = pathlib.Path(os.path.abspath(value))
    if path.exists() or path.is_symlink():
        fail("UNSAFE_OUTPUT")
    checked_directory_chain(path.parent, "UNSAFE_OUTPUT")
    return path


def checked_directory_chain(path: pathlib.Path, code: str) -> None:
    current = path
    while True:
        try:
            metadata = current.lstat()
        except OSError as error:
            raise CollectionError(code) from error
        if (
            current.is_symlink()
            or is_windows_reparse(metadata)
            or not stat.S_ISDIR(metadata.st_mode)
        ):
            fail(code)
        parent = current.parent
        if parent == current:
            return
        current = parent


def reject_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            fail("DUPLICATE_JSON_KEY")
        result[key] = value
    return result


def reject_nonfinite(_: str) -> None:
    fail("INVALID_JSON")


def load_json_snapshot(path: pathlib.Path, maximum_bytes: int) -> tuple[dict[str, Any], str]:
    flags = os.O_RDONLY | getattr(os, "O_BINARY", 0) | getattr(os, "O_NOFOLLOW", 0)
    try:
        descriptor = os.open(path, flags)
    except OSError as error:
        raise CollectionError("UNSAFE_PATH") from error
    try:
        before = os.fstat(descriptor)
        if (
            not stat.S_ISREG(before.st_mode)
            or is_windows_reparse(before)
            or before.st_size < 2
            or before.st_size > maximum_bytes
        ):
            fail("INPUT_LIMIT")
        chunks: list[bytes] = []
        remaining = before.st_size
        while remaining:
            chunk = os.read(descriptor, min(remaining, 1024 * 1024))
            if not chunk:
                fail("INPUT_CHANGED")
            chunks.append(chunk)
            remaining -= len(chunk)
        if os.read(descriptor, 1):
            fail("INPUT_CHANGED")
        after = os.fstat(descriptor)
        if (
            before.st_dev != after.st_dev
            or before.st_ino != after.st_ino
            or before.st_size != after.st_size
            or getattr(before, "st_mtime_ns", None) != getattr(after, "st_mtime_ns", None)
        ):
            fail("INPUT_CHANGED")
    finally:
        os.close(descriptor)
    payload = b"".join(chunks)
    try:
        document = json.loads(
            payload.decode("utf-8", errors="strict"),
            object_pairs_hook=reject_duplicate_keys,
            parse_constant=reject_nonfinite,
        )
    except (UnicodeError, json.JSONDecodeError) as error:
        raise CollectionError("INVALID_JSON") from error
    if not isinstance(document, dict):
        fail("INVALID_JSON")
    return document, hashlib.sha256(payload).hexdigest()


def exact_object(value: Any, keys: set[str], code: str) -> dict[str, Any]:
    if not isinstance(value, dict) or set(value) != keys:
        fail(code)
    return value


def valid_sha256(value: Any) -> bool:
    return isinstance(value, str) and SHA256_PATTERN.fullmatch(value) is not None


def parse_assignments(values: list[str], artifact: bool) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for assignment in values:
        if "=" not in assignment:
            fail("INVALID_ASSIGNMENT")
        profile, payload = assignment.split("=", 1)
        if profile not in EXPECTED_PROFILES or profile in result:
            fail("INVALID_ASSIGNMENT")
        if artifact:
            if ":" not in payload:
                fail("INVALID_ASSIGNMENT")
            artifact_id, digest = payload.split(":", 1)
            if DECIMAL_PATTERN.fullmatch(artifact_id) is None or not valid_sha256(digest):
                fail("INVALID_ASSIGNMENT")
            result[profile] = (artifact_id, digest)
        else:
            result[profile] = checked_input_path(payload)
    if set(result) != set(EXPECTED_PROFILES):
        fail("PROFILE_SET_INVALID")
    return result


def parse_producers(values: list[str]) -> dict[str, tuple[str, str, str]]:
    result: dict[str, tuple[str, str, str]] = {}
    for assignment in values:
        if "=" not in assignment:
            fail("INVALID_ASSIGNMENT")
        profile, payload = assignment.split("=", 1)
        parts = payload.split(":")
        if (
            profile not in EXPECTED_PROFILES
            or profile in result
            or len(parts) != 3
            or DECIMAL_PATTERN.fullmatch(parts[0]) is None
            or DECIMAL_PATTERN.fullmatch(parts[1]) is None
            or int(parts[1]) > 2147483647
            or SHA1_PATTERN.fullmatch(parts[2]) is None
        ):
            fail("INVALID_ASSIGNMENT")
        result[profile] = (parts[0], parts[1], parts[2])
    if set(result) != set(EXPECTED_PROFILES):
        fail("PROFILE_SET_INVALID")
    return result


def validate_source(document: dict[str, Any], revision: str) -> None:
    exact_object(document, SOURCE_KEYS, "SOURCE_INVALID")
    if (
        document["schema_version"] != "1.0"
        or document["kind"] != "aibc-source-revision"
        or document["product"] != "aibc"
        or document["product_version"] != "0.1.0"
        or document["vcs"] != "git"
        or document["object_format"] != "sha1"
        or document["revision"] != revision
        or not isinstance(document["tracked_files_count"], int)
        or isinstance(document["tracked_files_count"], bool)
        or not 1 <= document["tracked_files_count"] <= 10000
        or document["tracked_files_digest_contract"] != "aibc-git-index-v1-sha256"
        or SHA1_PATTERN.fullmatch(document["tree"] if isinstance(document["tree"], str) else "")
        is None
        or not valid_sha256(document["tracked_files_sha256"])
    ):
        fail("SOURCE_INVALID")


def validate_readiness(document: dict[str, Any], revision: str) -> dict[str, str]:
    exact_object(document, READINESS_KEYS, "READINESS_INVALID")
    if (
        document["schema_version"] != "1.1"
        or document["product"] != "aibc"
        or document["product_version"] != "0.1.0"
        or document["status"] != "blocked"
        or document["error_code"] is not None
    ):
        fail("READINESS_INVALID")
    source = document["source"]
    if not isinstance(source, dict) or source.get("status") != "verified" or source.get(
        "revision"
    ) != revision:
        fail("READINESS_INVALID")
    blockers = document["blockers"]
    if not isinstance(blockers, list) or not any(
        isinstance(item, dict)
        and item.get("code") == "PACKAGE_CONTENT_ATTESTATION_MISSING"
        and item.get("scope") == "global"
        for item in blockers
    ):
        fail("READINESS_INVALID")
    manifest_set = exact_object(document["manifest_set"], MANIFEST_SET_KEYS, "READINESS_INVALID")
    if (
        manifest_set["status"] != "complete"
        or manifest_set["trust"] != "provided_untrusted"
        or manifest_set["profile_count"] != 3
        or manifest_set["digest_contract"] != "aibc-profile-manifest-set-v1-sha256"
        or not valid_sha256(manifest_set["sha256"])
        or not valid_sha256(manifest_set["policy_contract_sha256"])
        or not isinstance(manifest_set["profiles"], list)
        or len(manifest_set["profiles"]) != 3
    ):
        fail("READINESS_INVALID")
    result: dict[str, str] = {}
    for entry in manifest_set["profiles"]:
        if not isinstance(entry, dict) or set(entry) != {"profile", "sha256"}:
            fail("READINESS_INVALID")
        profile = entry["profile"]
        digest = entry["sha256"]
        if profile not in EXPECTED_PROFILES or profile in result or not valid_sha256(digest):
            fail("READINESS_INVALID")
        result[profile] = digest
    if set(result) != set(EXPECTED_PROFILES):
        fail("READINESS_INVALID")
    return result


def validate_install_manifest(document: dict[str, Any]) -> None:
    exact_object(document, MANIFEST_KEYS, "INSTALL_MANIFEST_INVALID")
    if (
        document["schema_version"] != "1.0"
        or document["product"] != "aibc"
        or document["product_version"] != "0.1.0"
        or not isinstance(document["files"], list)
        or not document["files"]
    ):
        fail("INSTALL_MANIFEST_INVALID")


def write_new_output(path: pathlib.Path, document: dict[str, Any]) -> None:
    payload = (
        json.dumps(document, ensure_ascii=True, sort_keys=True, separators=(",", ":")) + "\n"
    ).encode("utf-8")
    flags = (
        os.O_WRONLY
        | os.O_CREAT
        | os.O_EXCL
        | getattr(os, "O_BINARY", 0)
        | getattr(os, "O_NOFOLLOW", 0)
    )
    try:
        descriptor = os.open(path, flags, 0o600)
    except OSError as error:
        raise CollectionError("UNSAFE_OUTPUT") from error
    try:
        view = memoryview(payload)
        while view:
            written = os.write(descriptor, view)
            if written <= 0:
                fail("OUTPUT_FAILED")
            view = view[written:]
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def main() -> int:
    parser = StrictArgumentParser(add_help=False)
    parser.add_argument("--repository", required=True)
    parser.add_argument("--workflow-ref", required=True)
    parser.add_argument("--git-ref", required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--run-id", required=True)
    parser.add_argument("--run-attempt", required=True)
    parser.add_argument("--source-manifest", required=True)
    parser.add_argument("--readiness-result", required=True)
    parser.add_argument("--profile-manifest", action="append", default=[])
    parser.add_argument("--profile-artifact", action="append", default=[])
    parser.add_argument("--profile-producer", action="append", default=[])
    parser.add_argument("--output", required=True)
    try:
        args = parser.parse_args()
        if (
            args.repository != EXPECTED_REPOSITORY
            or args.workflow_ref != EXPECTED_WORKFLOW_REF
            or args.git_ref != EXPECTED_GIT_REF
            or SHA1_PATTERN.fullmatch(args.revision) is None
            or DECIMAL_PATTERN.fullmatch(args.run_id) is None
            or DECIMAL_PATTERN.fullmatch(args.run_attempt) is None
            or int(args.run_attempt) > 2147483647
        ):
            fail("CONTEXT_INVALID")
        source_path = checked_input_path(args.source_manifest)
        readiness_path = checked_input_path(args.readiness_result)
        manifest_paths = parse_assignments(args.profile_manifest, artifact=False)
        artifacts = parse_assignments(args.profile_artifact, artifact=True)
        producers = parse_producers(args.profile_producer)
        output_path = checked_output_path(args.output)

        source, source_digest = load_json_snapshot(source_path, MAX_SOURCE_BYTES)
        readiness, readiness_digest = load_json_snapshot(readiness_path, MAX_READINESS_BYTES)
        validate_source(source, args.revision)
        readiness_profiles = validate_readiness(readiness, args.revision)

        records: list[dict[str, str]] = []
        artifact_ids: set[str] = set()
        for profile in EXPECTED_PROFILES:
            manifest, manifest_digest = load_json_snapshot(
                manifest_paths[profile], MAX_MANIFEST_BYTES
            )
            validate_install_manifest(manifest)
            artifact_id, artifact_digest = artifacts[profile]
            producer_run_id, producer_run_attempt, producer_revision = producers[profile]
            if artifact_id in artifact_ids:
                fail("ARTIFACT_SET_INVALID")
            artifact_ids.add(artifact_id)
            if (
                producer_run_id != args.run_id
                or producer_run_attempt != args.run_attempt
                or producer_revision != args.revision
            ):
                fail("PRODUCER_CONTEXT_MISMATCH")
            if (
                manifest_digest != readiness_profiles[profile]
                or artifact_digest != manifest_digest
            ):
                fail("DIGEST_MISMATCH")
            records.append(
                {
                    "profile": profile,
                    "artifact_id": artifact_id,
                    "artifact_sha256": artifact_digest,
                    "install_manifest_sha256": manifest_digest,
                    "producer_run_id": producer_run_id,
                    "producer_run_attempt": int(producer_run_attempt),
                    "producer_revision": producer_revision,
                }
            )

        manifest_set = readiness["manifest_set"]
        document = {
            "schema_version": "1.0",
            "kind": "aibc-github-promotion-collection",
            "product": "aibc",
            "product_version": "0.1.0",
            "repository": EXPECTED_REPOSITORY,
            "workflow_ref": EXPECTED_WORKFLOW_REF,
            "git_ref": EXPECTED_GIT_REF,
            "revision": args.revision,
            "run_id": args.run_id,
            "run_attempt": int(args.run_attempt),
            "environment": EXPECTED_ENVIRONMENT,
            "source": {
                "manifest_sha256": source_digest,
                "tree": source["tree"],
                "tracked_files_digest_contract": source["tracked_files_digest_contract"],
                "tracked_files_sha256": source["tracked_files_sha256"],
            },
            "readiness": {
                "result_sha256": readiness_digest,
                "status": readiness["status"],
                "policy_contract_sha256": manifest_set["policy_contract_sha256"],
                "manifest_set_digest_contract": manifest_set["digest_contract"],
                "manifest_set_sha256": manifest_set["sha256"],
            },
            "profiles": records,
        }
        write_new_output(output_path, document)
        return 0
    except CollectionError as error:
        print(f"promotion collection failed: {error}", file=sys.stderr)
        return 1
    except (OSError, UnicodeError, ValueError, TypeError, RecursionError):
        print("promotion collection failed: INTERNAL_ERROR", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
