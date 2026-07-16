#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import os
import pathlib
import struct
import subprocess
import tempfile


def make_fixture(path: pathlib.Path) -> None:
    payload = b"\x00"
    path.write_bytes(b"AIBCGRY1" + struct.pack("<IIIIIIQ", 1, 40, 1, 1, 1, 1, 1) + payload)


def send(process: subprocess.Popen[bytes], line: bytes) -> dict:
    assert process.stdin is not None and process.stdout is not None
    process.stdin.write(line + b"\n")
    process.stdin.flush()
    response = process.stdout.readline()
    assert response.endswith(b"\n"), response
    return json.loads(response.decode("utf-8"))


def envelope(request_id: str, method: str, **values: object) -> bytes:
    return json.dumps(
        {
            "protocol_version": "1.0",
            "request_id": request_id,
            "method": method,
            **values,
        },
        separators=(",", ":"),
    ).encode("utf-8")


def assert_error(response: dict, code: str) -> None:
    assert response["type"] == "error", response
    assert response["error"]["code"] == code, response


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--worker", required=True)
    parser.add_argument("--plugin", required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        root = pathlib.Path(temporary).resolve()
        image = root / "sample.aibcgray8"
        make_fixture(image)
        outside = root.parent / f"{root.name}-outside.aibcgray8"
        outside_directory = root.parent / f"{root.name}-outside-dir"
        outside_directory.mkdir()
        outside_nested = outside_directory / "nested.aibcgray8"
        make_fixture(outside)
        make_fixture(outside_nested)
        escape_directory = root / "escape-dir"
        link_created = False
        if os.name == "nt":
            linked = subprocess.run(
                ["cmd", "/d", "/c", "mklink", "/J", str(escape_directory), str(outside_directory)],
                check=False,
                capture_output=True,
            )
            link_created = linked.returncode == 0
        else:
            escape_directory.symlink_to(outside_directory, target_is_directory=True)
            link_created = True
        try:
            process = subprocess.Popen(
                [args.worker, "--plugin", args.plugin, "--allow-root", str(root)],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            response = send(process, envelope("one", "capabilities"))
            assert response["type"] == "result"

            negative_cases = [
                (b"", "invalid_utf8"),
                (b'{"protocol_version":', "invalid_value"),
                (b'{"a":1,"a":2}', "duplicate_key"),
                (b'{"value":[]}', "invalid_value"),
                (b'{"value":{}}', "invalid_value"),
                (b"{\"value\":\"\xff\"}", "invalid_utf8"),
                (envelope("unknown-field", "capabilities")[:-1] + b',"extra":1}', "unknown_field"),
                (envelope("unknown-method", "other"), "unknown_method"),
                (envelope("x" * 129, "capabilities"), "invalid_envelope"),
            ]
            for line, code in negative_cases:
                assert_error(send(process, line), code)
                assert send(process, envelope("recover", "capabilities"))["type"] == "result"

            exact = envelope("boundary", "capabilities")
            exact += b" " * (65536 - len(exact))
            assert len(exact) == 65536
            assert send(process, exact)["type"] == "result"
            assert_error(send(process, b"x" * 65537), "line_too_large")
            assert send(process, envelope("recover-limit", "capabilities"))["type"] == "result"

            assert_error(
                send(
                    process,
                    envelope(
                        "bad-max",
                        "decode",
                        input_path=str(image),
                        max_symbols=257,
                    ),
                ),
                "invalid_max_symbols",
            )
            assert_error(
                send(
                    process,
                    envelope(
                        "bad-deadline",
                        "decode",
                        input_path=str(image),
                        deadline_ms=120001,
                    ),
                ),
                "invalid_deadline",
            )
            assert_error(
                send(
                    process,
                    envelope(
                        "nul-path",
                        "decode",
                        input_path=str(image) + "\x00suffix",
                    ),
                ),
                "invalid_input_path",
            )
            escaped = send(
                process,
                envelope("escape", "decode", input_path=str(outside), max_symbols=1),
            )
            assert escaped["type"] == "result"
            assert escaped["result"]["status"] == "source_unavailable"
            if link_created:
                linked_escape = send(
                    process,
                    envelope(
                        "linked-escape",
                        "decode",
                        input_path=str(escape_directory / outside_nested.name),
                    ),
                )
                assert linked_escape["type"] == "result"
                assert linked_escape["result"]["status"] == "source_unavailable"
            decoded = send(
                process,
                envelope(
                    "decode-1",
                    "decode",
                    input_path=str(image),
                    max_symbols=1,
                    deadline_ms=0,
                ),
            )
            assert decoded["type"] == "result"
            assert decoded["result"]["status"] == "no_symbol"
            response = send(process, envelope("bye", "shutdown"))
            assert response["result"]["status"] == "ok"
            assert process.wait(timeout=5) == 0
            assert process.stderr is not None and process.stderr.read() == b""
        finally:
            if link_created:
                if os.name == "nt":
                    escape_directory.rmdir()
                else:
                    escape_directory.unlink()
            outside.unlink(missing_ok=True)
            outside_nested.unlink(missing_ok=True)
            outside_directory.rmdir()

        eof_process = subprocess.Popen(
            [args.worker, "--allow-root", str(root)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        assert eof_process.stdin is not None
        eof_process.stdin.close()
        assert eof_process.wait(timeout=5) == 0
        assert eof_process.stdout is not None and eof_process.stdout.read() == b""

        broken_process = subprocess.Popen(
            [args.worker, "--plugin", args.plugin, "--allow-root", str(root)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        assert broken_process.stdout is not None
        broken_process.stdout.close()
        assert broken_process.stdin is not None
        broken_process.stdin.write(envelope("broken-pipe", "capabilities") + b"\n")
        broken_process.stdin.flush()
        broken_process.stdin.close()
        assert broken_process.wait(timeout=5) == 0
        assert broken_process.stderr is not None and broken_process.stderr.read() == b""

        invalid_root = subprocess.run(
            [args.worker, "--allow-root", str(image)],
            check=False,
            capture_output=True,
            timeout=5,
        )
        assert invalid_root.returncode == 2
        assert invalid_root.stdout == b""
        assert invalid_root.stderr.replace(b"\r\n", b"\n") == b"worker_startup_invalid\n"
        relative_root = subprocess.run(
            [args.worker, "--allow-root", "."],
            check=False,
            capture_output=True,
            timeout=5,
        )
        assert relative_root.returncode == 2
        assert relative_root.stdout == b""
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
