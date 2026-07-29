#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import pathlib
import subprocess
import sys
import tempfile
from typing import Any

import jsonschema


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def run_git(root: pathlib.Path, *arguments: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["git", "-C", str(root), *arguments],
        check=False,
        capture_output=True,
        text=True,
        timeout=30,
    )


def require_git(root: pathlib.Path, *arguments: str) -> None:
    result = run_git(root, *arguments)
    require(result.returncode == 0, f"git {' '.join(arguments)} failed: {result.stderr}")


def initialize_repository(root: pathlib.Path) -> None:
    root.mkdir()
    require_git(root, "init", "--initial-branch=main")
    require_git(root, "config", "user.name", "AIBC Test")
    require_git(root, "config", "user.email", "aibc-test@example.invalid")
    (root / "tracked.txt").write_text("tracked\n", encoding="utf-8", newline="\n")
    (root / "executable.sh").write_text("#!/bin/sh\nexit 0\n", encoding="utf-8", newline="\n")
    if os.name != "nt":
        os.chmod(root / "executable.sh", 0o755)
    require_git(root, "add", "--all")
    require_git(root, "commit", "-m", "fixture")


def invoke(
    tool: pathlib.Path,
    root: pathlib.Path,
    output: pathlib.Path,
    expected_exit: int,
    *,
    version: str = "0.1.0",
    root_argument: str | None = None,
    working_directory: pathlib.Path | None = None,
) -> subprocess.CompletedProcess[str]:
    environment = os.environ.copy()
    environment["PYTHONDONTWRITEBYTECODE"] = "1"
    result = subprocess.run(
        [
            sys.executable,
            "-B",
            str(tool),
            "--root",
            root_argument if root_argument is not None else str(root),
            "--output",
            str(output),
            "--product-version",
            version,
        ],
        check=False,
        capture_output=True,
        text=True,
        timeout=30,
        env=environment,
        cwd=working_directory,
    )
    require(result.returncode == expected_exit, f"unexpected exit: {result.stderr}")
    require(result.stdout == "", "source tool wrote protocol-external stdout")
    if expected_exit == 0:
        require(result.stderr == "", f"source tool wrote stderr: {result.stderr}")
    else:
        require(result.stderr.endswith("\n"), "source tool error was not line terminated")
        require(result.stderr.count("\n") == 1, "source tool emitted multiple error lines")
    return result


def canonical_sha256(value: Any) -> str:
    payload = json.dumps(
        value, ensure_ascii=True, sort_keys=True, separators=(",", ":")
    ).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def expected_index_digest(root: pathlib.Path) -> str:
    result = run_git(root, "ls-files", "--stage", "-z")
    require(result.returncode == 0, "could not inspect fixture index")
    entries: list[dict[str, str]] = []
    for record in result.stdout.split("\0"):
        if not record:
            continue
        metadata, path = record.split("\t", 1)
        mode, blob, stage = metadata.split(" ")
        require(stage == "0", "fixture index was not stage zero")
        entries.append({"path": path, "mode": mode, "blob": blob})
    entries.sort(key=lambda item: item["path"])
    return canonical_sha256(
        {"kind": "aibc-git-index", "schema_version": "1.0", "entries": entries}
    )


def test_git_output_parsers(tool: pathlib.Path) -> None:
    specification = importlib.util.spec_from_file_location("aibc_source_tool", tool)
    require(specification is not None and specification.loader is not None, "tool import failed")
    module = importlib.util.module_from_spec(specification)
    specification.loader.exec_module(module)
    object_id = b"a" * 40
    invalid_indexes = (
        b"100644 " + object_id + b" 0\tbad-\xff\0",
        b"100644 " + object_id + b" 1\tstage.txt\0",
        b"120000 " + object_id + b" 0\tlink.txt\0",
        b"160000 " + object_id + b" 0\tsubmodule\0",
        b"100644 " + b"0" * 40 + b" 0\tnull.txt\0",
        (
            b"100644 "
            + object_id
            + b" 0\tdup.txt\0"
            + b"100644 "
            + object_id
            + b" 0\tdup.txt\0"
        ),
    )
    for payload in invalid_indexes:
        try:
            module.parse_index_entries(payload, "sha1")
        except module.SourceManifestError as error:
            require(error.code == "GIT_INDEX_INVALID", "index parser error drifted")
        else:
            raise AssertionError("malformed Git index output was accepted")
    for payload in (b"h tracked.txt\0", b"S tracked.txt\0", b"H bad-\xff\0"):
        try:
            module.parse_index_flags(payload)
        except module.SourceManifestError as error:
            require(error.code == "GIT_INDEX_INVALID", "flag parser error drifted")
        else:
            raise AssertionError("unsafe Git index flag output was accepted")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--tool", required=True, type=pathlib.Path)
    parser.add_argument("--schema", required=True, type=pathlib.Path)
    args = parser.parse_args()

    tool = args.tool.resolve(strict=True)
    test_git_output_parsers(tool)
    schema = json.loads(args.schema.resolve(strict=True).read_text(encoding="utf-8"))
    jsonschema.Draft202012Validator.check_schema(schema)
    validator = jsonschema.Draft202012Validator(schema)

    with tempfile.TemporaryDirectory(prefix="aibc-source-manifest-") as temporary:
        base = pathlib.Path(temporary)
        root = base / "repository"
        initialize_repository(root)

        first_path = base / "source-first.json"
        second_path = base / "source-second.json"
        invoke(tool, root, first_path, 0)
        invoke(tool, root, second_path, 0)
        relative_path = base / "source-relative-root.json"
        invoke(
            tool,
            root,
            relative_path,
            0,
            root_argument=".",
            working_directory=root,
        )
        first = json.loads(first_path.read_text(encoding="utf-8"))
        second = json.loads(second_path.read_text(encoding="utf-8"))
        validator.validate(first)
        require(first == second, "source manifest was not deterministic")
        require(
            json.loads(relative_path.read_text(encoding="utf-8")) == first,
            "relative repository root changed source identity",
        )
        require(
            first["tracked_files_sha256"] == expected_index_digest(root),
            "tracked index digest contract drifted",
        )

        existing = base / "existing.json"
        existing.write_text("sentinel\n", encoding="utf-8", newline="\n")
        result = invoke(tool, root, existing, 1)
        require(result.stderr == "OUTPUT_ALREADY_EXISTS\n", "existing output error drifted")
        require(existing.read_text(encoding="utf-8") == "sentinel\n", "existing output changed")

        inside = root / "source.json"
        result = invoke(tool, root, inside, 1)
        require(result.stderr == "OUTPUT_INSIDE_SOURCE\n", "inside-source output was accepted")

        invalid_version = base / "invalid-version.json"
        result = invoke(tool, root, invalid_version, 1, version="0.1")
        require(result.stderr == "INVALID_PRODUCT_VERSION\n", "invalid version was accepted")

        nested = root / "nested"
        nested.mkdir()
        result = invoke(tool, nested, base / "nested.json", 1)
        require(result.stderr == "GIT_IDENTITY_INVALID\n", "non-root checkout was accepted")

        (root / "untracked.txt").write_text("ignored\n", encoding="utf-8", newline="\n")
        untracked_path = base / "untracked.json"
        invoke(tool, root, untracked_path, 0)
        require(
            json.loads(untracked_path.read_text(encoding="utf-8")) == first,
            "untracked files changed the tracked source identity",
        )
        (root / "untracked.txt").unlink()

        tracked = root / "tracked.txt"
        tracked.write_text("dirty\n", encoding="utf-8", newline="\n")
        result = invoke(tool, root, base / "dirty.json", 1)
        require(result.stderr == "GIT_TRACKED_TREE_DIRTY\n", "dirty worktree was accepted")
        require_git(root, "restore", "tracked.txt")

        tracked.write_text("staged\n", encoding="utf-8", newline="\n")
        require_git(root, "add", "tracked.txt")
        result = invoke(tool, root, base / "staged.json", 1)
        require(result.stderr == "GIT_TRACKED_TREE_DIRTY\n", "dirty index was accepted")
        require_git(root, "restore", "--staged", "tracked.txt")
        require_git(root, "restore", "tracked.txt")

        require_git(root, "update-index", "--assume-unchanged", "tracked.txt")
        result = invoke(tool, root, base / "assume.json", 1)
        require(result.stderr == "GIT_INDEX_INVALID\n", "assume-unchanged was accepted")
        require_git(root, "update-index", "--no-assume-unchanged", "tracked.txt")

        require_git(root, "update-index", "--skip-worktree", "tracked.txt")
        result = invoke(tool, root, base / "skip.json", 1)
        require(result.stderr == "GIT_INDEX_INVALID\n", "skip-worktree was accepted")
        require_git(root, "update-index", "--no-skip-worktree", "tracked.txt")

        linked_parent = base / "linked-parent"
        try:
            os.symlink(base, linked_parent, target_is_directory=True)
        except OSError:
            pass
        else:
            result = invoke(tool, root, linked_parent / "linked.json", 1)
            require(result.stderr == "UNSAFE_OUTPUT\n", "linked output parent was accepted")
            linked_root = base / "linked-root"
            os.symlink(root, linked_root, target_is_directory=True)
            result = invoke(tool, linked_root, base / "linked-root.json", 1)
            require(result.stderr == "UNSAFE_ROOT\n", "linked source root was accepted")

        for unsafe in (
            r"\\?\D:\aibc-source.json",
            r"\\.\D:\aibc-source.json",
            r"\??\D:\aibc-source.json",
            r"\\server\share\aibc-source.json",
            r"D:\safe\name:stream",
            r"D:\safe\NUL.json",
            r"D:\safe\name.json.",
        ):
            result = invoke(tool, root, pathlib.Path(unsafe), 1)
            require(result.stderr == "UNSAFE_OUTPUT\n", f"unsafe path accepted: {unsafe}")

    with tempfile.TemporaryDirectory(prefix="aibc-source-symlink-") as temporary:
        base = pathlib.Path(temporary)
        root = base / "repository"
        initialize_repository(root)
        if os.name != "nt":
            os.symlink("tracked.txt", root / "tracked-link")
            require_git(root, "add", "tracked-link")
            require_git(root, "commit", "-m", "tracked symlink")
            result = invoke(tool, root, base / "symlink.json", 1)
            require(result.stderr == "GIT_INDEX_INVALID\n", "tracked symlink was accepted")

    with tempfile.TemporaryDirectory(prefix="aibc-source-no-head-") as temporary:
        base = pathlib.Path(temporary)
        root = base / "repository"
        root.mkdir()
        require_git(root, "init", "--initial-branch=main")
        result = invoke(tool, root, base / "no-head.json", 1)
        require(result.stderr == "GIT_COMMAND_FAILED\n", "repository without HEAD was accepted")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
