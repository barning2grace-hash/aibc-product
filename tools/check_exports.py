#!/usr/bin/env python3
from __future__ import annotations

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys


def read_allow(path: pathlib.Path) -> set[str]:
    return {
        line.strip()
        for line in path.read_text(encoding="utf-8").splitlines()
        if line.strip() and not line.lstrip().startswith("#")
    }


def run(command: list[str]) -> str:
    return subprocess.run(
        command, check=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True
    ).stdout


def find_dumpbin() -> str | None:
    discovered = shutil.which("dumpbin")
    if discovered:
        return discovered
    program_files = os.environ.get("ProgramFiles(x86)")
    if not program_files:
        return None
    vswhere = pathlib.Path(program_files) / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if not vswhere.is_file():
        return None
    try:
        installation = run(
            [
                str(vswhere),
                "-latest",
                "-products",
                "*",
                "-requires",
                "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                "-property",
                "installationPath",
            ]
        ).strip()
    except subprocess.CalledProcessError:
        return None
    candidates = sorted(
        (pathlib.Path(installation) / "VC" / "Tools" / "MSVC").glob(
            "*/bin/Hostx64/x64/dumpbin.exe"
        ),
        reverse=True,
    )
    return str(candidates[0]) if candidates else None


def windows_exports(library: pathlib.Path) -> set[str]:
    dumpbin = find_dumpbin()
    if dumpbin:
        output = run([dumpbin, "/nologo", "/exports", str(library)])
        exports: set[str] = set()
        for line in output.splitlines():
            match = re.match(r"\s*\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)", line)
            if match:
                exports.add(match.group(1).split("=")[0])
        return exports
    objdump = shutil.which("objdump")
    if not objdump:
        raise RuntimeError("neither dumpbin nor objdump is available")
    output = run([objdump, "-p", str(library)])
    exports: set[str] = set()
    in_name_table = False
    for line in output.splitlines():
        if line.strip() == "[Ordinal/Name Pointer] Table":
            in_name_table = True
            continue
        if not in_name_table:
            continue
        match = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s*$", line)
        if match:
            exports.add(match.group(1))
        elif exports and line.strip():
            break
    return exports


def elf_exports(library: pathlib.Path) -> set[str]:
    nm = shutil.which("nm")
    if not nm:
        raise RuntimeError("nm is unavailable")
    output = run([nm, "-D", "--defined-only", str(library)])
    exports = set()
    for line in output.splitlines():
        fields = line.split()
        if fields:
            name = fields[-1].split("@@")[0].split("@")[0]
            if name and not name.startswith("AIBC_"):
                exports.add(name)
    return exports


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--library", required=True, type=pathlib.Path)
    parser.add_argument("--allow", required=True, type=pathlib.Path)
    args = parser.parse_args()
    expected = read_allow(args.allow)
    actual = windows_exports(args.library) if args.library.suffix.lower() == ".dll" else elf_exports(args.library)
    if actual != expected:
        print(f"export mismatch for {args.library.name}", file=sys.stderr)
        print(f"missing: {sorted(expected - actual)}", file=sys.stderr)
        print(f"unexpected: {sorted(actual - expected)}", file=sys.stderr)
        return 1
    print(f"export audit passed: {args.library.name} ({len(actual)} symbols)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
