#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile


def run(tool: pathlib.Path, root: pathlib.Path, output: pathlib.Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [
            sys.executable,
            str(tool),
            "--root",
            str(root),
            "--output",
            str(output),
            "--product-version",
            "0.1.0",
        ],
        check=False,
        capture_output=True,
        text=True,
        timeout=10,
    )


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--tool", required=True, type=pathlib.Path)
    args = parser.parse_args()
    tool = args.tool.resolve(strict=True)

    with tempfile.TemporaryDirectory(prefix="aibc-manifest-test-") as temporary:
        base = pathlib.Path(temporary)
        root = base / "root"
        (root / "nested").mkdir(parents=True)
        (root / "z.txt").write_bytes(b"z\n")
        (root / "nested" / "a.bin").write_bytes(b"a\x00b")

        first = base / "first.json"
        second = base / "second.json"
        first_result = run(tool, root, first)
        second_result = run(tool, root, second)
        require(first_result.returncode == 0, first_result.stderr)
        require(second_result.returncode == 0, second_result.stderr)
        require(first.read_bytes() == second.read_bytes(), "manifest output is not deterministic")

        document = json.loads(first.read_text(encoding="utf-8"))
        require(document["schema_version"] == "1.0", "unexpected schema version")
        require(document["product"] == "aibc", "unexpected product")
        require(document["product_version"] == "0.1.0", "unexpected product version")
        require(
            [entry["path"] for entry in document["files"]] == ["nested/a.bin", "z.txt"],
            "manifest paths are not sorted",
        )
        first_entry = document["files"][0]
        require(first_entry["type"] == "file", "regular file type missing")
        require(first_entry["size"] == 3, "regular file size mismatch")
        require(first_entry["sha256"] == hashlib.sha256(b"a\x00b").hexdigest(), "hash mismatch")
        require(str(root) not in first.read_text(encoding="utf-8"), "root path leaked")

        inside_result = run(tool, root, root / "manifest.json")
        require(inside_result.returncode != 0, "output inside root was accepted")

        root_link = base / "root-link"
        try:
            root_link.symlink_to(root, target_is_directory=True)
        except OSError:
            pass
        else:
            root_link_result = run(tool, root_link, base / "root-link.json")
            require(root_link_result.returncode != 0, "symlink manifest root was accepted")

        link_root = base / "links"
        link_root.mkdir()
        (link_root / "target").write_bytes(b"target")
        try:
            (link_root / "safe-link").symlink_to("target")
        except OSError:
            pass
        else:
            safe_result = run(tool, link_root, base / "links.json")
            if os.name == "nt":
                require(safe_result.returncode != 0, "Windows reparse point was accepted")
            else:
                require(safe_result.returncode == 0, safe_result.stderr)
                links = json.loads((base / "links.json").read_text(encoding="utf-8"))["files"]
                require(links[0]["path"] == "safe-link", "safe link ordering mismatch")
                require(links[0]["target"] == "target", "safe link target mismatch")

            (link_root / "safe-link").unlink()
            (link_root / "escape-link").symlink_to(base / "outside")
            (base / "outside").write_bytes(b"outside")
            escape_result = run(tool, link_root, base / "escape.json")
            require(escape_result.returncode != 0, "escaping link was accepted")

        if hasattr(os, "mkfifo"):
            fifo_root = base / "fifo"
            fifo_root.mkdir()
            os.mkfifo(fifo_root / "pipe")
            fifo_result = run(tool, fifo_root, base / "fifo.json")
            require(fifo_result.returncode != 0, "non-regular FIFO was accepted")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
