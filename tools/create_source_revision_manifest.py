#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import re
import stat
import subprocess
import sys
from typing import Any


FILE_ATTRIBUTE_REPARSE_POINT = 0x0400
MAX_GIT_OUTPUT_BYTES = 16 * 1024 * 1024
MAX_TRACKED_FILES = 10000
OBJECT_ID_PATTERN = re.compile(r"(?:[0-9a-f]{40}|[0-9a-f]{64})")
VERSION_PATTERN = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")
SUPPORTED_MODES = frozenset({"100644", "100755"})
WINDOWS_RESERVED_NAMES = frozenset(
    {"con", "prn", "aux", "nul"}
    | {f"com{index}" for index in range(1, 10)}
    | {f"lpt{index}" for index in range(1, 10)}
)


class SourceManifestError(RuntimeError):
    def __init__(self, code: str) -> None:
        super().__init__(code)
        self.code = code


class StrictArgumentParser(argparse.ArgumentParser):
    def error(self, message: str) -> None:
        del message
        raise SourceManifestError("INVALID_ARGUMENTS")


def fail(code: str) -> None:
    raise SourceManifestError(code)


def is_windows_reparse(metadata: os.stat_result) -> bool:
    return os.name == "nt" and bool(
        getattr(metadata, "st_file_attributes", 0) & FILE_ATTRIBUTE_REPARSE_POINT
    )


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


def checked_existing_path(value: str, code: str, *, directory: bool) -> pathlib.Path:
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


def checked_output_path(value: str, root: pathlib.Path) -> pathlib.Path:
    reject_windows_namespace(value, "UNSAFE_OUTPUT")
    output = pathlib.Path(os.path.abspath(value))
    parent = checked_existing_path(str(output.parent), "UNSAFE_OUTPUT", directory=True)
    output = parent / output.name
    if not output.name or output.name in (".", ".."):
        fail("UNSAFE_OUTPUT")
    try:
        output.relative_to(root)
    except ValueError:
        pass
    else:
        fail("OUTPUT_INSIDE_SOURCE")
    if output.exists():
        fail("OUTPUT_ALREADY_EXISTS")
    return output


def git_environment() -> dict[str, str]:
    environment = {
        "GIT_CONFIG_NOSYSTEM": "1",
        "GIT_NO_REPLACE_OBJECTS": "1",
        "GIT_OPTIONAL_LOCKS": "0",
        "LC_ALL": "C",
        "PATH": os.environ.get("PATH", ""),
    }
    for name in ("SystemRoot", "SYSTEMROOT", "WINDIR"):
        value = os.environ.get(name)
        if value:
            environment[name] = value
    return environment


def run_git(root: pathlib.Path, arguments: list[str]) -> bytes:
    try:
        result = subprocess.run(
            [
                "git",
                "-c",
                "core.fsmonitor=false",
                "-c",
                "core.quotepath=false",
                "-C",
                str(root),
                *arguments,
            ],
            check=False,
            capture_output=True,
            timeout=30,
            env=git_environment(),
            shell=False,
        )
    except (OSError, subprocess.SubprocessError):
        fail("GIT_COMMAND_FAILED")
    if (
        result.returncode != 0
        or result.stderr
        or len(result.stdout) > MAX_GIT_OUTPUT_BYTES
    ):
        fail("GIT_COMMAND_FAILED")
    return result.stdout


def decode_line(value: bytes, code: str) -> str:
    try:
        result = value.decode("utf-8", errors="strict").strip()
    except UnicodeError:
        fail(code)
    if not result or "\n" in result or "\r" in result:
        fail(code)
    return result


def canonical_sha256(value: Any) -> str:
    payload = json.dumps(
        value, ensure_ascii=True, sort_keys=True, separators=(",", ":")
    ).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def parse_index_entries(payload: bytes, object_format: str) -> list[dict[str, str]]:
    object_length = 40 if object_format == "sha1" else 64
    entries: list[dict[str, str]] = []
    seen: set[str] = set()
    for record in payload.split(b"\0"):
        if not record:
            continue
        try:
            metadata, path_bytes = record.split(b"\t", 1)
            mode_bytes, object_bytes, stage_bytes = metadata.split(b" ", 2)
            mode = mode_bytes.decode("ascii", errors="strict")
            object_id = object_bytes.decode("ascii", errors="strict")
            stage = stage_bytes.decode("ascii", errors="strict")
            path = path_bytes.decode("utf-8", errors="strict")
        except (UnicodeError, ValueError):
            fail("GIT_INDEX_INVALID")
        pure = pathlib.PurePosixPath(path)
        if (
            mode not in SUPPORTED_MODES
            or len(object_id) != object_length
            or OBJECT_ID_PATTERN.fullmatch(object_id) is None
            or set(object_id) == {"0"}
            or stage != "0"
            or not path
            or "\0" in path
            or "\\" in path
            or pure.is_absolute()
            or any(part in ("", ".", "..") for part in pure.parts)
            or pure.as_posix() != path
            or path in seen
        ):
            fail("GIT_INDEX_INVALID")
        seen.add(path)
        entries.append({"path": path, "mode": mode, "blob": object_id})
        if len(entries) > MAX_TRACKED_FILES:
            fail("GIT_INDEX_INVALID")
    entries.sort(key=lambda item: item["path"])
    if not entries:
        fail("GIT_INDEX_INVALID")
    return entries


def parse_index_flags(payload: bytes) -> list[str]:
    paths: list[str] = []
    seen: set[str] = set()
    for record in payload.split(b"\0"):
        if not record:
            continue
        try:
            marker, path_bytes = record[:1], record[2:]
            separator = record[1:2]
            path = path_bytes.decode("utf-8", errors="strict")
        except UnicodeError:
            fail("GIT_INDEX_INVALID")
        pure = pathlib.PurePosixPath(path)
        if (
            marker != b"H"
            or separator != b" "
            or not path
            or "\\" in path
            or pure.is_absolute()
            or any(part in ("", ".", "..") for part in pure.parts)
            or pure.as_posix() != path
            or path in seen
        ):
            fail("GIT_INDEX_INVALID")
        seen.add(path)
        paths.append(path)
        if len(paths) > MAX_TRACKED_FILES:
            fail("GIT_INDEX_INVALID")
    paths.sort()
    if not paths:
        fail("GIT_INDEX_INVALID")
    return paths


def collect_git_snapshot(root: pathlib.Path) -> dict[str, Any]:
    top_level = decode_line(
        run_git(root, ["rev-parse", "--show-toplevel"]), "GIT_IDENTITY_INVALID"
    )
    object_format = decode_line(
        run_git(root, ["rev-parse", "--show-object-format"]),
        "GIT_IDENTITY_INVALID",
    )
    revision = decode_line(
        run_git(root, ["rev-parse", "--verify", "HEAD^{commit}"]),
        "GIT_IDENTITY_INVALID",
    )
    tree = decode_line(
        run_git(root, ["rev-parse", "--verify", "HEAD^{tree}"]),
        "GIT_IDENTITY_INVALID",
    )
    status = run_git(root, ["status", "--porcelain=v1", "-z", "--untracked-files=no"])
    index = run_git(root, ["ls-files", "--stage", "-z"])
    flags = run_git(root, ["ls-files", "-v", "-z"])
    return {
        "top_level": top_level,
        "object_format": object_format,
        "revision": revision,
        "tree": tree,
        "status": status,
        "index": index,
        "flags": flags,
    }


def collect_source_state(root: pathlib.Path, product_version: str) -> dict[str, Any]:
    if VERSION_PATTERN.fullmatch(product_version) is None:
        fail("INVALID_PRODUCT_VERSION")
    beginning = collect_git_snapshot(root)
    top_level = pathlib.Path(beginning["top_level"]).resolve(strict=True)
    if top_level != root:
        fail("GIT_IDENTITY_INVALID")
    object_format = beginning["object_format"]
    if object_format not in ("sha1", "sha256"):
        fail("GIT_IDENTITY_INVALID")
    revision = beginning["revision"]
    tree = beginning["tree"]
    expected_length = 40 if object_format == "sha1" else 64
    if (
        len(revision) != expected_length
        or len(tree) != expected_length
        or OBJECT_ID_PATTERN.fullmatch(revision) is None
        or OBJECT_ID_PATTERN.fullmatch(tree) is None
    ):
        fail("GIT_IDENTITY_INVALID")
    if beginning["status"]:
        fail("GIT_TRACKED_TREE_DIRTY")
    entries = parse_index_entries(beginning["index"], object_format)
    flagged_paths = parse_index_flags(beginning["flags"])
    if flagged_paths != [entry["path"] for entry in entries]:
        fail("GIT_INDEX_INVALID")
    ending = collect_git_snapshot(root)
    if ending != beginning:
        fail("GIT_SOURCE_CHANGED")
    digest_contract = {
        "kind": "aibc-git-index",
        "schema_version": "1.0",
        "entries": entries,
    }
    return {
        "schema_version": "1.0",
        "kind": "aibc-source-revision",
        "product": "aibc",
        "product_version": product_version,
        "vcs": "git",
        "object_format": object_format,
        "revision": revision,
        "tree": tree,
        "tracked_files_count": len(entries),
        "tracked_files_digest_contract": "aibc-git-index-v1-sha256",
        "tracked_files_sha256": canonical_sha256(digest_contract),
    }


def write_new_manifest(output: pathlib.Path, document: dict[str, Any]) -> None:
    payload = (
        json.dumps(document, ensure_ascii=True, indent=2, sort_keys=True) + "\n"
    ).encode("utf-8")
    flags = os.O_CREAT | os.O_EXCL | os.O_WRONLY
    if hasattr(os, "O_BINARY"):
        flags |= os.O_BINARY
    if hasattr(os, "O_NOFOLLOW"):
        flags |= os.O_NOFOLLOW
    descriptor = -1
    try:
        descriptor = os.open(output, flags, 0o600)
        with os.fdopen(descriptor, "wb", closefd=True) as destination:
            descriptor = -1
            destination.write(payload)
            destination.flush()
            os.fsync(destination.fileno())
    except FileExistsError:
        fail("OUTPUT_ALREADY_EXISTS")
    except OSError:
        fail("UNSAFE_OUTPUT")
    finally:
        if descriptor >= 0:
            os.close(descriptor)


def main() -> int:
    parser = StrictArgumentParser(add_help=False)
    parser.add_argument("--root", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--product-version", required=True)
    try:
        args = parser.parse_args()
        root = checked_existing_path(args.root, "UNSAFE_ROOT", directory=True)
        output = checked_output_path(args.output, root)
        document = collect_source_state(root, args.product_version)
        write_new_manifest(output, document)
        return 0
    except SourceManifestError as error:
        sys.stderr.write(error.code + "\n")
        return 1
    except (OSError, UnicodeError, ValueError, TypeError, RecursionError):
        sys.stderr.write("SOURCE_MANIFEST_FAILED\n")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
