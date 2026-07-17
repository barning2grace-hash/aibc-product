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


FILE_ATTRIBUTE_REPARSE_POINT = 0x0400
VERSION_PATTERN = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+")


class ManifestError(RuntimeError):
    pass


def is_within(path: pathlib.Path, root: pathlib.Path) -> bool:
    return path == root or root in path.parents


def is_windows_reparse(metadata: os.stat_result) -> bool:
    attributes = getattr(metadata, "st_file_attributes", 0)
    return os.name == "nt" and bool(attributes & FILE_ATTRIBUTE_REPARSE_POINT)


def sha256_file(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def symlink_entry(path: pathlib.Path, root: pathlib.Path, relative: str) -> dict[str, object]:
    target = os.readlink(path)
    if os.path.isabs(target) or pathlib.PureWindowsPath(target).is_absolute():
        raise ManifestError(f"unsafe_symlink:{relative}")
    try:
        resolved = (path.parent / target).resolve(strict=True)
    except OSError as error:
        raise ManifestError(f"unsafe_symlink:{relative}") from error
    if not is_within(resolved, root):
        raise ManifestError(f"unsafe_symlink:{relative}")
    return {"path": relative, "type": "symlink", "target": target.replace("\\", "/")}


def collect_entries(root: pathlib.Path) -> list[dict[str, object]]:
    requested_root = pathlib.Path(os.path.abspath(root))
    root_metadata = requested_root.lstat()
    if (
        not stat.S_ISDIR(root_metadata.st_mode)
        or requested_root.is_symlink()
        or is_windows_reparse(root_metadata)
    ):
        raise ManifestError("unsafe_root")
    root = requested_root.resolve(strict=True)

    entries: list[dict[str, object]] = []
    for directory, child_directories, files in os.walk(root, topdown=True, followlinks=False):
        child_directories.sort()
        files.sort()
        base = pathlib.Path(directory)

        retained_directories: list[str] = []
        for name in child_directories:
            path = base / name
            relative = path.relative_to(root).as_posix()
            metadata = path.lstat()
            if is_windows_reparse(metadata):
                raise ManifestError(f"unsafe_reparse:{relative}")
            if path.is_symlink():
                entries.append(symlink_entry(path, root, relative))
            elif stat.S_ISDIR(metadata.st_mode):
                retained_directories.append(name)
            else:
                raise ManifestError(f"non_regular_entry:{relative}")
        child_directories[:] = retained_directories

        for name in files:
            path = base / name
            relative = path.relative_to(root).as_posix()
            metadata = path.lstat()
            if is_windows_reparse(metadata):
                raise ManifestError(f"unsafe_reparse:{relative}")
            if path.is_symlink():
                entries.append(symlink_entry(path, root, relative))
            elif stat.S_ISREG(metadata.st_mode):
                entries.append(
                    {
                        "path": relative,
                        "type": "file",
                        "size": metadata.st_size,
                        "sha256": sha256_file(path),
                    }
                )
            else:
                raise ManifestError(f"non_regular_entry:{relative}")

    entries.sort(key=lambda entry: str(entry["path"]))
    return entries


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=pathlib.Path)
    parser.add_argument("--output", required=True, type=pathlib.Path)
    parser.add_argument("--product-version", required=True)
    args = parser.parse_args()

    try:
        if VERSION_PATTERN.fullmatch(args.product_version) is None:
            raise ManifestError("invalid_product_version")
        requested_root = pathlib.Path(os.path.abspath(args.root))
        root = requested_root.resolve(strict=True)
        output = args.output.resolve(strict=False)
        if is_within(output, root):
            raise ManifestError("output_inside_root")
        if output.exists() and (output.is_symlink() or is_windows_reparse(output.lstat())):
            raise ManifestError("unsafe_output")
        entries = collect_entries(requested_root)
        document = {
            "schema_version": "1.0",
            "product": "aibc",
            "product_version": args.product_version,
            "files": entries,
        }
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(document, indent=2) + "\n", encoding="utf-8", newline="\n")
    except (ManifestError, OSError) as error:
        print(f"install manifest failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
