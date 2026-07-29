#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import struct
import subprocess
import tempfile

import jsonschema


REQUEST_ID = re.compile(r"[A-Za-z0-9._:-]{1,128}")


def unique_object(pairs: list[tuple[str, object]]) -> dict[str, object]:
    result: dict[str, object] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key: {key}")
        result[key] = value
    return result


def make_fixture(path: pathlib.Path) -> None:
    payload = b"\x00"
    path.write_bytes(b"AIBCGRY1" + struct.pack("<IIIIIIQ", 1, 40, 1, 1, 1, 1, 1) + payload)


def load_validator(path: pathlib.Path) -> jsonschema.Draft202012Validator:
    return jsonschema.Draft202012Validator(json.loads(path.read_text(encoding="utf-8")))


def send(
    process: subprocess.Popen[bytes],
    line: bytes,
    response_validators: dict[str, jsonschema.Draft202012Validator],
) -> dict:
    assert process.stdin is not None and process.stdout is not None
    process.stdin.write(line + b"\n")
    process.stdin.flush()
    response = process.stdout.readline()
    assert response.endswith(b"\n"), response
    assert b"\r" not in response
    value = json.loads(response.decode("utf-8"))
    response_validators[value["protocol_version"]].validate(value)
    try:
        request = json.loads(line.decode("utf-8"), object_pairs_hook=unique_object)
    except (UnicodeDecodeError, json.JSONDecodeError, ValueError):
        request = None
    if (
        isinstance(request, dict)
        and request.get("protocol_version") in response_validators
        and isinstance(request.get("request_id"), str)
        and REQUEST_ID.fullmatch(request["request_id"]) is not None
    ):
        assert value["request_id"] == request["request_id"], value
    return value


def envelope(request_id: str, method: str, version: str = "1.0", **values: object) -> bytes:
    return json.dumps(
        {
            "protocol_version": version,
            "request_id": request_id,
            "method": method,
            **values,
        },
        separators=(",", ":"),
    ).encode("utf-8")


def assert_error(response: dict, code: str, version: str = "1.0") -> None:
    assert response["protocol_version"] == version, response
    assert response["type"] == "error", response
    assert response["error"]["code"] == code, response


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--worker", required=True)
    parser.add_argument("--plugin", required=True)
    parser.add_argument("--schema-root", required=True, type=pathlib.Path)
    args = parser.parse_args()

    response_validators = {
        "1.0": load_validator(args.schema_root / "worker-response.v1.schema.json"),
        "1.1": load_validator(args.schema_root / "worker-response.v1.1.schema.json"),
    }
    capabilities_validators = {
        "1.0": load_validator(args.schema_root / "capabilities.v1.schema.json"),
        "1.1": load_validator(args.schema_root / "capabilities.v1.1.schema.json"),
    }
    decode_validators = {
        "1.0": load_validator(args.schema_root / "decode-result.v1.schema.json"),
        "1.1": load_validator(args.schema_root / "decode-result.v1.1.schema.json"),
    }
    request_1_1 = load_validator(args.schema_root / "worker-request.v1.1.schema.json")
    valid_request_1_1 = json.loads(
        envelope(
            "schema-valid",
            "decode",
            "1.1",
            input_path="C:/fixture.aibcgray8",
            roi_x=0,
            roi_y=0,
            roi_width=1,
            roi_height=1,
            orientation_degrees=270,
            trace="basic",
        )
    )
    request_1_1.validate(valid_request_1_1)
    partial_request = dict(valid_request_1_1)
    del partial_request["roi_height"]
    assert not request_1_1.is_valid(partial_request)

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
        inside_directory = root / "inside-dir"
        inside_directory.mkdir()
        inside_nested = inside_directory / "nested.aibcgray8"
        make_fixture(inside_nested)
        inside_link = root / "inside-link"
        link_created = False
        inside_link_created = False
        if os.name == "nt":
            linked = subprocess.run(
                ["cmd", "/d", "/c", "mklink", "/J", str(escape_directory), str(outside_directory)],
                check=False,
                capture_output=True,
            )
            assert linked.returncode == 0, linked.stderr
            link_created = True
            linked_inside = subprocess.run(
                ["cmd", "/d", "/c", "mklink", "/J", str(inside_link), str(inside_directory)],
                check=False,
                capture_output=True,
            )
            assert linked_inside.returncode == 0, linked_inside.stderr
            inside_link_created = True
        else:
            escape_directory.symlink_to(outside_directory, target_is_directory=True)
            link_created = True
            inside_link.symlink_to(inside_directory, target_is_directory=True)
            inside_link_created = True
        process: subprocess.Popen[bytes] | None = None
        try:
            process = subprocess.Popen(
                [args.worker, "--plugin", args.plugin, "--allow-root", str(root)],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            response = send(process, envelope("one", "capabilities"), response_validators)
            assert response["type"] == "result"
            capabilities_validators["1.0"].validate(response["result"])
            assert "roi" not in response["result"]["feature_flags"]

            response_1_1 = send(
                process, envelope("one-v11", "capabilities", "1.1"), response_validators
            )
            assert response_1_1["type"] == "result"
            capabilities_validators["1.1"].validate(response_1_1["result"])
            assert response_1_1["result"]["feature_flags"]["roi"] is True
            assert response_1_1["result"]["feature_flags"]["orientation"] is True
            assert response_1_1["result"]["feature_flags"]["basic_trace"] is True

            negative_cases = [
                (b"", "invalid_utf8", "1.0"),
                (b'{"protocol_version":', "invalid_value", "1.0"),
                (b'{"a":1,"a":2}', "duplicate_key", "1.0"),
                (b'{"value":[]}', "invalid_value", "1.0"),
                (b'{"value":{}}', "invalid_value", "1.0"),
                (b"{\"value\":\"\xff\"}", "invalid_utf8", "1.0"),
                (
                    envelope("unknown-field", "capabilities")[:-1] + b',"extra":1}',
                    "unknown_field",
                    "1.0",
                ),
                (
                    envelope("old-new-field", "decode", input_path=str(image))[:-1]
                    + b',"trace":"basic"}',
                    "unknown_field",
                    "1.0",
                ),
                (envelope("unknown-method", "other"), "unknown_method", "1.0"),
                (envelope("unknown-method-v11", "other", "1.1"), "unknown_method", "1.1"),
                (envelope("x" * 129, "capabilities"), "invalid_envelope", "1.0"),
                (envelope("bad id", "capabilities"), "invalid_envelope", "1.0"),
                (
                    b'{"protocol_version":"1.0","request_id":"first",'
                    b'"request_id":"second","method":"capabilities"}',
                    "duplicate_key",
                    "1.0",
                ),
                (
                    b'{"protocol_version":"1.1","request_id":1,"method":"capabilities"}',
                    "invalid_envelope",
                    "1.1",
                ),
                (
                    b'{"protocol_version":"1.2","request_id":"bad","method":"capabilities"}',
                    "invalid_envelope",
                    "1.0",
                ),
            ]
            for line, code, version in negative_cases:
                assert_error(send(process, line, response_validators), code, version)
                recovered = send(
                    process,
                    envelope(f"recover-{version}", "capabilities", version),
                    response_validators,
                )
                assert recovered["type"] == "result"

            exact = envelope("boundary", "capabilities")
            exact += b" " * (65536 - len(exact))
            assert len(exact) == 65536
            assert send(process, exact, response_validators)["type"] == "result"
            assert_error(send(process, b"x" * 65537, response_validators), "line_too_large")
            assert (
                send(
                    process,
                    envelope("recover-limit", "capabilities"),
                    response_validators,
                )["type"]
                == "result"
            )

            assert_error(
                send(
                    process,
                    envelope("bad-max", "decode", input_path=str(image), max_symbols=257),
                    response_validators,
                ),
                "invalid_max_symbols",
            )
            assert_error(
                send(
                    process,
                    envelope("bad-deadline", "decode", input_path=str(image), deadline_ms=120001),
                    response_validators,
                ),
                "invalid_deadline",
            )
            assert_error(
                send(
                    process,
                    envelope("nul-path", "decode", input_path=str(image) + "\x00suffix"),
                    response_validators,
                ),
                "invalid_input_path",
            )

            roi_fields = ("roi_x", "roi_y", "roi_width", "roi_height")
            for field in roi_fields:
                assert_error(
                    send(
                        process,
                        envelope(
                            f"partial-{field}",
                            "decode",
                            "1.1",
                            input_path=str(image),
                            **{field: 1},
                        ),
                        response_validators,
                    ),
                    "invalid_roi",
                    "1.1",
                )
            invalid_roi_values = [
                {"roi_x": -1, "roi_y": 0, "roi_width": 1, "roi_height": 1},
                {"roi_x": 4294967296, "roi_y": 0, "roi_width": 1, "roi_height": 1},
                {"roi_x": 0, "roi_y": 0, "roi_width": 0, "roi_height": 1},
                {"roi_x": 0, "roi_y": 0, "roi_width": 4294967296, "roi_height": 1},
                {"roi_x": "0", "roi_y": 0, "roi_width": 1, "roi_height": 1},
            ]
            for index, values in enumerate(invalid_roi_values):
                assert_error(
                    send(
                        process,
                        envelope(
                            f"bad-roi-{index}",
                            "decode",
                            "1.1",
                            input_path=str(image),
                            **values,
                        ),
                        response_validators,
                    ),
                    "invalid_roi",
                    "1.1",
                )
            for index, value in enumerate((-1, 45, 360, "90")):
                assert_error(
                    send(
                        process,
                        envelope(
                            f"bad-orientation-{index}",
                            "decode",
                            "1.1",
                            input_path=str(image),
                            orientation_degrees=value,
                        ),
                        response_validators,
                    ),
                    "invalid_orientation",
                    "1.1",
                )
            for index, value in enumerate(("full", 1, True)):
                assert_error(
                    send(
                        process,
                        envelope(
                            f"bad-trace-{index}",
                            "decode",
                            "1.1",
                            input_path=str(image),
                            trace=value,
                        ),
                        response_validators,
                    ),
                    "invalid_trace",
                    "1.1",
                )

            escaped = send(
                process,
                envelope("escape", "decode", input_path=str(outside), max_symbols=1),
                response_validators,
            )
            assert escaped["type"] == "result"
            decode_validators["1.0"].validate(escaped["result"])
            assert escaped["result"]["status"] == "source_unavailable"
            if link_created:
                linked_escape = send(
                    process,
                    envelope(
                        "linked-escape",
                        "decode",
                        input_path=str(escape_directory / outside_nested.name),
                    ),
                    response_validators,
                )
                assert linked_escape["type"] == "result"
                decode_validators["1.0"].validate(linked_escape["result"])
                assert linked_escape["result"]["status"] == "source_unavailable"
            if inside_link_created:
                linked_inside = send(
                    process,
                    envelope(
                        "linked-inside",
                        "decode",
                        input_path=str(inside_link / inside_nested.name),
                    ),
                    response_validators,
                )
                assert linked_inside["type"] == "result"
                decode_validators["1.0"].validate(linked_inside["result"])
                assert linked_inside["result"]["status"] == "source_unavailable"

            decoded = send(
                process,
                envelope(
                    "decode-1",
                    "decode",
                    input_path=str(image),
                    max_symbols=1,
                    deadline_ms=0,
                ),
                response_validators,
            )
            assert decoded["type"] == "result"
            decode_validators["1.0"].validate(decoded["result"])
            assert decoded["result"]["status"] == "no_symbol"
            assert "trace" not in decoded["result"]

            decoded_1_1 = send(
                process,
                envelope("decode-v11", "decode", "1.1", input_path=str(image)),
                response_validators,
            )
            assert decoded_1_1["type"] == "result"
            decode_validators["1.1"].validate(decoded_1_1["result"])
            assert decoded_1_1["result"]["status"] == "no_symbol"
            assert decoded_1_1["result"]["trace"] == []

            for orientation in (0, 90, 180, 270):
                oriented = send(
                    process,
                    envelope(
                        f"orientation-{orientation}",
                        "decode",
                        "1.1",
                        input_path=str(image),
                        roi_x=0,
                        roi_y=0,
                        roi_width=1,
                        roi_height=1,
                        orientation_degrees=orientation,
                        trace="none",
                    ),
                    response_validators,
                )
                assert oriented["type"] == "result"
                decode_validators["1.1"].validate(oriented["result"])
                assert oriented["result"]["status"] == "no_symbol"
                assert oriented["result"]["trace"] == []

            traced = send(
                process,
                envelope(
                    "traced",
                    "decode",
                    "1.1",
                    input_path=str(image),
                    roi_x=0,
                    roi_y=0,
                    roi_width=1,
                    roi_height=1,
                    orientation_degrees=270,
                    trace="basic",
                ),
                response_validators,
            )
            assert traced["type"] == "result"
            decode_validators["1.1"].validate(traced["result"])
            assert traced["result"]["status"] == "no_symbol"
            assert [event["stage"] for event in traced["result"]["trace"]] == [1, 2, 3, 4, 5]

            semantic_roi = send(
                process,
                envelope(
                    "semantic-roi",
                    "decode",
                    "1.1",
                    input_path=str(image),
                    roi_x=1,
                    roi_y=1,
                    roi_width=1,
                    roi_height=1,
                ),
                response_validators,
            )
            assert semantic_roi["type"] == "result"
            decode_validators["1.1"].validate(semantic_roi["result"])
            assert semantic_roi["result"]["status"] == "invalid_request"
            assert semantic_roi["result"]["trace"] == []

            response = send(
                process, envelope("bye", "shutdown", "1.1"), response_validators
            )
            assert response["protocol_version"] == "1.1"
            assert response["result"]["status"] == "ok"
            assert process.wait(timeout=5) == 0
            assert process.stdout is not None and process.stdout.read() == b""
            assert process.stderr is not None and process.stderr.read() == b""
        finally:
            if process is not None and process.poll() is None:
                process.kill()
                process.wait(timeout=5)
            if link_created:
                if os.name == "nt":
                    escape_directory.rmdir()
                else:
                    escape_directory.unlink()
            if inside_link_created:
                if os.name == "nt":
                    inside_link.rmdir()
                else:
                    inside_link.unlink()
            outside.unlink(missing_ok=True)
            outside_nested.unlink(missing_ok=True)
            outside_directory.rmdir()

        mutable_root = root / "mutable-root"
        mutable_root.mkdir()
        retired_root = root / "retired-root"
        swapped_target = root / "swapped-target"
        swapped_target.mkdir()
        swapped_image = swapped_target / "swapped.aibcgray8"
        make_fixture(swapped_image)
        swap_process = subprocess.Popen(
            [args.worker, "--plugin", args.plugin, "--allow-root", str(mutable_root)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        root_replaced = False
        swap_link_created = False
        try:
            assert send(
                swap_process,
                envelope("swap-ready", "capabilities"),
                response_validators,
            )["type"] == "result"
            try:
                mutable_root.rename(retired_root)
                root_replaced = True
            except OSError:
                assert os.name == "nt" and mutable_root.is_dir() and not retired_root.exists()

            if root_replaced:
                mutable_root.mkdir()
                replacement_image = mutable_root / "replacement.aibcgray8"
                make_fixture(replacement_image)
                replaced = send(
                    swap_process,
                    envelope(
                        "root-ordinary-replacement",
                        "decode",
                        input_path=str(replacement_image),
                    ),
                    response_validators,
                )
                assert replaced["type"] == "result"
                decode_validators["1.0"].validate(replaced["result"])
                assert replaced["result"]["status"] == "source_unavailable"
                replacement_image.unlink()
                mutable_root.rmdir()

                if os.name == "nt":
                    linked = subprocess.run(
                        [
                            "cmd",
                            "/d",
                            "/c",
                            "mklink",
                            "/J",
                            str(mutable_root),
                            str(swapped_target),
                        ],
                        check=False,
                        capture_output=True,
                    )
                    assert linked.returncode == 0, linked.stderr
                    swap_link_created = True
                else:
                    mutable_root.symlink_to(swapped_target, target_is_directory=True)
                    swap_link_created = True
            else:
                stable_image = mutable_root / "stable.aibcgray8"
                make_fixture(stable_image)
                stable = send(
                    swap_process,
                    envelope("root-lock-stable", "decode", input_path=str(stable_image)),
                    response_validators,
                )
                assert stable["type"] == "result"
                decode_validators["1.0"].validate(stable["result"])
                assert stable["result"]["status"] == "no_symbol"
            if swap_link_created:
                swapped = send(
                    swap_process,
                    envelope(
                        "root-linked-replacement",
                        "decode",
                        input_path=str(mutable_root / swapped_image.name),
                    ),
                    response_validators,
                )
                assert swapped["type"] == "result"
                decode_validators["1.0"].validate(swapped["result"])
                assert swapped["result"]["status"] == "source_unavailable"
            send(swap_process, envelope("swap-bye", "shutdown"), response_validators)
            assert swap_process.wait(timeout=5) == 0
        finally:
            if swap_process.poll() is None:
                swap_process.kill()
                swap_process.wait(timeout=5)
            if swap_link_created:
                if os.name == "nt":
                    mutable_root.rmdir()
                else:
                    mutable_root.unlink()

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
