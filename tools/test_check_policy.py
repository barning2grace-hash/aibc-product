#!/usr/bin/env python3
from __future__ import annotations

import argparse
import pathlib
import subprocess
import sys
import tempfile


def run_case(
    policy: pathlib.Path, content: str, expect_secret: bool, filename: str = "candidate.env"
) -> None:
    with tempfile.TemporaryDirectory() as temporary:
        root = pathlib.Path(temporary)
        (root / "CMakeLists.txt").write_text("cmake_minimum_required(VERSION 3.24)\n", encoding="utf-8")
        candidate = root / filename
        candidate.write_text(content, encoding="utf-8")
        completed = subprocess.run(
            [sys.executable, str(policy), "--root", str(root)],
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="strict",
            timeout=15,
        )
        if expect_secret:
            assert completed.returncode == 1, completed
            assert f"{filename}:1:possible_secret" in completed.stderr, completed
            assert content.strip() not in completed.stderr, completed
        else:
            assert completed.returncode == 0, completed
            assert completed.stderr == "", completed


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--policy", required=True, type=pathlib.Path)
    args = parser.parse_args()

    sensitive_cases = [
        ("API" + "_KEY=not-a-placeholder-value\n", "candidate.env"),
        ("access" + "_token: 'abcdefghijk'\n", "candidate.env"),
        ("DB_PASS" + 'WORD="abcdefghijk"\n', "candidate.env"),
        ("AIBC_API" + "_KEY=abcdefghijk\n", ".env"),
        ("MY_CLIENT" + "_SECRET=abcdefghijk\n", ".env.local"),
        ("DB_PASS" + "WORD=abcdefghijk\n", ".ENV.local"),
        ("AUTH" + "ORIZATION=Bearer abcdefghijk\n", "candidate.env"),
        ("set(APP_API" + '_KEY "abcdefghijk")\n', "secrets.cmake"),
        ("-----BEGIN " + "PRIVATE KEY-----\n", "private.pem"),
        ("-----BEGIN " + "ENCRYPTED PRIVATE KEY-----\n", "encrypted.key"),
        ("-----BEGIN " + "DSA PRIVATE KEY-----\n", "dsa.pem"),
    ]
    placeholder_cases = [
        ("API" + "_KEY=your_api_key_here\n", "candidate.env"),
        ("DB_PASS" + "WORD=<REDACTED>\n", ".env"),
        ("client" + "_secret=example_value\n", ".env.local"),
        ("set(APP_PASS" + "WORD your_password_here)\n", "secrets.cmake"),
    ]
    for content, filename in sensitive_cases:
        run_case(args.policy, content, True, filename)
    for content, filename in placeholder_cases:
        run_case(args.policy, content, False, filename)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
