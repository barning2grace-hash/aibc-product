#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import sys


TEXT_SUFFIXES = {
    ".c", ".cc", ".cpp", ".h", ".hpp", ".cmake", ".json", ".js", ".mjs", ".ts", ".py", ".yml", ".yaml",
    ".md", ".txt", ".toml", ".ini", ".env", ".pem", ".key",
}
PATH_SENSITIVE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".cmake", ".js", ".mjs", ".ts", ".py"}
EXCLUDED_PARTS = {".git", "build", "node_modules", "dist"}
FORBIDDEN_GOVERNANCE_FILES = {
    pathlib.Path("AGENTS.md"),
    pathlib.Path("PLANS.md"),
    pathlib.Path("CODEX_FIRST_COMMAND.txt"),
    pathlib.Path("prompts/01_BOOTSTRAP_PRODUCT.md"),
    pathlib.Path("prompts/02_HANXIN_VERTICAL_SLICE.md"),
    pathlib.Path("prompts/03_MCP_GATEWAY.md"),
    pathlib.Path("docs/ARCHITECTURE.md"),
    pathlib.Path("docs/ABI_AND_PLUGIN.md"),
    pathlib.Path("docs/MCP_CONTRACT.md"),
    pathlib.Path("docs/SECURITY.md"),
    pathlib.Path("docs/QUALITY_GATES.md"),
    pathlib.Path("docs/REPO_LAYOUT.md"),
    pathlib.Path("docs/plans/20260715-bootstrap-product.md"),
}

SECRET_KEY = (
    r"(?:[A-Za-z0-9]+[_-])*(?:api[_-]?key|access[_-]?token|client[_-]?secret|password|passwd)"
)
SECRET_ASSIGNMENT = re.compile(
    rf"(?im)(?<![A-Za-z0-9]){SECRET_KEY}\b"
    r"\s*[:=]\s*(?P<value>\"[^\"\r\n]*\"|'[^'\r\n]*'|[^\s#;,\r\n]+)"
)
CMAKE_SECRET_ASSIGNMENT = re.compile(
    rf"(?im)\bset\s*\(\s*{SECRET_KEY}\b"
    r"\s+(?P<value>\"[^\"\r\n]*\"|'[^'\r\n]*'|[^\s)#;,\r\n]+)"
)
BEARER_ASSIGNMENT = re.compile(
    r"(?im)\bauthorization\b\s*[:=]\s*['\"]?bearer\s+[A-Za-z0-9._~+/-]{8,}"
)
PRIVATE_KEY_MARKER = re.compile(
    r"-----BEGIN (?:(?:RSA|EC|OPENSSH|DSA|ENCRYPTED) )?PRIVATE KEY-----"
)
SECRET_PLACEHOLDER = re.compile(
    r"(?i)^(?:<[^>]+>|your[_-].*|example(?:[_-].*)?|dummy(?:[_-].*)?|test(?:[_-].*)?|"
    r"changeme|redacted|none|null)$"
)


def candidate_files(root: pathlib.Path):
    for directory, child_directories, files in os.walk(root):
        child_directories[:] = [
            name for name in child_directories if name not in EXCLUDED_PARTS
        ]
        base = pathlib.Path(directory)
        for name in files:
            path = base / name
            folded_name = name.casefold()
            if (
                path.suffix.lower() in TEXT_SUFFIXES
                or folded_name == ".env"
                or folded_name.startswith(".env.")
                or name in {
                    "CMakeLists.txt",
                    "package-lock.json",
                }
            ):
                yield path


def possible_secret_offsets(text: str) -> list[int]:
    offsets: list[int] = []
    for pattern in (SECRET_ASSIGNMENT, CMAKE_SECRET_ASSIGNMENT):
        for match in pattern.finditer(text):
            value = match.group("value")
            if len(value) >= 2 and value[0] == value[-1] and value[0] in {'"', "'"}:
                value = value[1:-1]
            if len(value) >= 8 and SECRET_PLACEHOLDER.fullmatch(value) is None:
                offsets.append(match.start())
    offsets.extend(match.start() for match in BEARER_ASSIGNMENT.finditer(text))
    offsets.extend(match.start() for match in PRIVATE_KEY_MARKER.finditer(text))
    return sorted(offsets)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=pathlib.Path)
    args = parser.parse_args()
    root = args.root.resolve()
    checkout_paths = {str(root).casefold(), root.as_posix().casefold()}
    forbidden = [("z" + "bar").lower(), ("zx" + "ing").lower()]
    violations: list[tuple[pathlib.Path, int, str]] = []
    for path in candidate_files(root):
        try:
            text = path.read_text(encoding="utf-8")
        except UnicodeDecodeError:
            violations.append((path, 0, "non_utf8_text"))
            continue
        lowered = text.lower()
        relative = path.relative_to(root)
        if "\ufffd" in text:
            violations.append((path, text[: text.index("\ufffd")].count("\n") + 1, "replacement_character"))
        if path.suffix.lower() in PATH_SENSITIVE_SUFFIXES or path.name == "CMakeLists.txt":
            folded = text.casefold()
            if any(checkout_path in folded for checkout_path in checkout_paths):
                violations.append((path, 0, "embedded_checkout_path"))
        if relative not in FORBIDDEN_GOVERNANCE_FILES:
            for term in forbidden:
                if term in lowered:
                    line = lowered[: lowered.index(term)].count("\n") + 1
                    violations.append((path, line, "forbidden_identifier"))
        for offset in possible_secret_offsets(text):
            violations.append((path, text[:offset].count("\n") + 1, "possible_secret"))
        date_macro = "__DA" + "TE__"
        time_macro = "__TI" + "ME__"
        if date_macro in text or time_macro in text:
            violations.append((path, 0, "nondeterministic_build_macro"))
    package = root / "services" / "aibc-mcp" / "package.json"
    lockfile = root / "services" / "aibc-mcp" / "package-lock.json"
    if package.exists():
        data = json.loads(package.read_text(encoding="utf-8"))
        for group in ("dependencies", "devDependencies"):
            for name, version in data.get(group, {}).items():
                if not re.fullmatch(r"\d+\.\d+\.\d+(?:[-+][A-Za-z0-9.-]+)?", version):
                    violations.append((package, 0, f"unpinned_dependency:{name}"))
        if not lockfile.exists():
            violations.append((package, 0, "missing_lockfile"))
    cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    if "FetchContent" in cmake or "ExternalProject" in cmake:
        violations.append((root / "CMakeLists.txt", 0, "unapproved_native_download"))
    if violations:
        for path, line, code in violations:
            print(f"{path.relative_to(root)}:{line}:{code}", file=sys.stderr)
        return 1
    print("repository policy checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
