#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import subprocess
import sys
import tempfile
from typing import Any, Callable

from jsonschema import Draft202012Validator


PROFILES = (
    "linux-x86_64",
    "windows-mingw-x86_64",
    "windows-msvc-x86_64",
)
REVISION = "1" * 40


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def write_json(path: pathlib.Path, document: dict[str, Any]) -> None:
    path.write_text(
        json.dumps(document, ensure_ascii=True, sort_keys=True, separators=(",", ":")) + "\n",
        encoding="utf-8",
        newline="\n",
    )


def sha256(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def create_fixture(base: pathlib.Path) -> dict[str, Any]:
    base.mkdir()
    source = base / "source.json"
    write_json(
        source,
        {
            "schema_version": "1.0",
            "kind": "aibc-source-revision",
            "product": "aibc",
            "product_version": "0.1.0",
            "vcs": "git",
            "object_format": "sha1",
            "revision": REVISION,
            "tree": "2" * 40,
            "tracked_files_count": 17,
            "tracked_files_digest_contract": "aibc-git-index-v1-sha256",
            "tracked_files_sha256": "3" * 64,
        },
    )

    manifests: dict[str, pathlib.Path] = {}
    digests: dict[str, str] = {}
    for index, profile in enumerate(PROFILES, start=1):
        path = base / f"{profile}.json"
        write_json(
            path,
            {
                "schema_version": "1.0",
                "product": "aibc",
                "product_version": "0.1.0",
                "files": [
                    {
                        "path": f"bin/profile-{index}",
                        "type": "file",
                        "size": index,
                        "sha256": str(index) * 64,
                    }
                ],
            },
        )
        manifests[profile] = path
        digests[profile] = sha256(path)

    readiness = base / "readiness.json"
    write_json(
        readiness,
        {
            "schema_version": "1.1",
            "product": "aibc",
            "product_version": "0.1.0",
            "status": "blocked",
            "blockers": [
                {"code": "PACKAGE_CONTENT_ATTESTATION_MISSING", "scope": "global"}
            ],
            "dependencies": {},
            "license": {},
            "sbom": {},
            "profiles": [],
            "error_code": None,
            "source": {"status": "verified", "revision": REVISION},
            "manifest_set": {
                "status": "complete",
                "trust": "provided_untrusted",
                "profile_count": 3,
                "digest_contract": "aibc-profile-manifest-set-v1-sha256",
                "sha256": "4" * 64,
                "policy_contract_sha256": "5" * 64,
                "profiles": [
                    {"profile": profile, "sha256": digests[profile]} for profile in PROFILES
                ],
            },
            "evidence": {
                "remote_ci": "missing",
                "reproducibility": "missing",
                "signature": "missing",
                "provenance": "missing",
            },
        },
    )
    return {
        "source": source,
        "readiness": readiness,
        "manifests": manifests,
        "digests": digests,
    }


def command(tool: pathlib.Path, fixture: dict[str, Any], output: pathlib.Path) -> list[str]:
    result = [
        sys.executable,
        "-B",
        str(tool),
        "--repository",
        "barning2grace-hash/aibc-product",
        "--workflow-ref",
        "barning2grace-hash/aibc-product/.github/workflows/"
        "promotion-evidence.yml@refs/heads/main",
        "--git-ref",
        "refs/heads/main",
        "--revision",
        REVISION,
        "--run-id",
        "9007199254740993",
        "--run-attempt",
        "2",
        "--source-manifest",
        str(fixture["source"]),
        "--readiness-result",
        str(fixture["readiness"]),
    ]
    for index, profile in enumerate(PROFILES, start=101):
        result.extend(["--profile-manifest", f"{profile}={fixture['manifests'][profile]}"])
        result.extend(
            ["--profile-artifact", f"{profile}={index}:{fixture['digests'][profile]}"]
        )
        result.extend(
            [
                "--profile-producer",
                f"{profile}=9007199254740993:2:{REVISION}",
            ]
        )
    result.extend(["--output", str(output)])
    return result


def run(arguments: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        arguments,
        check=False,
        capture_output=True,
        text=True,
        timeout=15,
    )


def replace_argument(arguments: list[str], option: str, value: str) -> list[str]:
    result = list(arguments)
    result[result.index(option) + 1] = value
    return result


def expect_failure(arguments: list[str], label: str) -> None:
    result = run(arguments)
    require(result.returncode == 1, f"{label} unexpectedly succeeded: {result.stdout}")
    require(result.stdout == "", f"{label} polluted stdout")
    require(result.stderr.startswith("promotion collection failed: "), f"{label} stderr")


def mutate_case(
    root: pathlib.Path,
    tool: pathlib.Path,
    label: str,
    mutation: Callable[[dict[str, Any], list[str]], list[str]],
) -> None:
    fixture = create_fixture(root / label)
    arguments = command(tool, fixture, root / f"{label}.out.json")
    expect_failure(mutation(fixture, arguments), label)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--tool", required=True, type=pathlib.Path)
    parser.add_argument("--schema", required=True, type=pathlib.Path)
    args = parser.parse_args()
    tool = args.tool.resolve(strict=True)
    schema_path = args.schema.resolve(strict=True)
    schema = json.loads(schema_path.read_text(encoding="utf-8"))
    Draft202012Validator.check_schema(schema)
    validator = Draft202012Validator(schema)

    with tempfile.TemporaryDirectory(prefix="aibc-github-collection-") as temporary:
        root = pathlib.Path(temporary)
        fixture = create_fixture(root / "valid")
        output = root / "collection.json"
        valid = run(command(tool, fixture, output))
        require(valid.returncode == 0, valid.stderr)
        require(valid.stdout == "", "valid generator polluted stdout")
        require(valid.stderr == "", "valid generator polluted stderr")
        document = json.loads(output.read_text(encoding="utf-8"))
        validator.validate(document)
        require(document["run_id"] == "9007199254740993", "run id lost precision")
        require(document["run_attempt"] == 2, "run attempt mismatch")
        require([item["profile"] for item in document["profiles"]] == list(PROFILES), "order")
        require(output.read_bytes().count(b"\n") == 1, "output must be one canonical line")
        expect_failure(command(tool, fixture, output), "existing output")

        mutate_case(
            root,
            tool,
            "repository",
            lambda _fixture, arguments: replace_argument(
                arguments, "--repository", "Other/aibc-product"
            ),
        )
        mutate_case(
            root,
            tool,
            "workflow",
            lambda _fixture, arguments: replace_argument(
                arguments,
                "--workflow-ref",
                "barning2grace-hash/aibc-product/.github/workflows/"
                "other.yml@refs/heads/main",
            ),
        )
        mutate_case(
            root,
            tool,
            "attempt",
            lambda _fixture, arguments: replace_argument(arguments, "--run-attempt", "0"),
        )
        mutate_case(
            root,
            tool,
            "relative",
            lambda _fixture, arguments: replace_argument(
                arguments, "--source-manifest", "relative.json"
            ),
        )

        def remove_profile(_fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            result = list(arguments)
            index = len(result) - 8
            del result[index : index + 6]
            return result

        mutate_case(root, tool, "missing-profile", remove_profile)

        def duplicate_artifact(_fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            result = list(arguments)
            positions = [i for i, value in enumerate(result) if value == "--profile-artifact"]
            second = positions[1] + 1
            profile, payload = result[second].split("=", 1)
            _, digest = payload.split(":", 1)
            result[second] = f"{profile}=101:{digest}"
            return result

        mutate_case(root, tool, "duplicate-artifact", duplicate_artifact)

        def stale_producer(_fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            result = list(arguments)
            position = result.index("--profile-producer") + 1
            profile, payload = result[position].split("=", 1)
            run_id, _attempt, revision = payload.split(":")
            result[position] = f"{profile}={run_id}:1:{revision}"
            return result

        mutate_case(root, tool, "stale-producer-attempt", stale_producer)

        def mismatched_digest(_fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            result = list(arguments)
            position = result.index("--profile-artifact") + 1
            profile, payload = result[position].split("=", 1)
            artifact_id, _ = payload.split(":", 1)
            result[position] = f"{profile}={artifact_id}:{'f' * 64}"
            return result

        mutate_case(root, tool, "digest", mismatched_digest)

        def mutate_manifest(fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            fixture["manifests"][PROFILES[0]].write_bytes(b"{}\n")
            return arguments

        mutate_case(root, tool, "manifest-mutation", mutate_manifest)

        def wrong_source(fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            document = json.loads(fixture["source"].read_text(encoding="utf-8"))
            document["revision"] = "9" * 40
            write_json(fixture["source"], document)
            return arguments

        mutate_case(root, tool, "source-revision", wrong_source)

        def partial_readiness(fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            document = json.loads(fixture["readiness"].read_text(encoding="utf-8"))
            document["manifest_set"]["status"] = "partial"
            write_json(fixture["readiness"], document)
            return arguments

        mutate_case(root, tool, "partial-readiness", partial_readiness)

        def duplicate_key(fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            fixture["source"].write_text(
                '{"schema_version":"1.0","schema_version":"1.0"}\n',
                encoding="utf-8",
            )
            return arguments

        mutate_case(root, tool, "duplicate-key", duplicate_key)

        def nonfinite(fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            fixture["source"].write_text('{"value":NaN}\n', encoding="utf-8")
            return arguments

        mutate_case(root, tool, "nonfinite", nonfinite)

        def oversized(fixture: dict[str, Any], arguments: list[str]) -> list[str]:
            fixture["source"].write_bytes(b"{" + b" " * (1024 * 1024) + b"}\n")
            return arguments

        mutate_case(root, tool, "oversized", oversized)

        symlink_fixture = create_fixture(root / "symlink")
        link = root / "source-link.json"
        try:
            link.symlink_to(symlink_fixture["source"])
        except OSError:
            pass
        else:
            expect_failure(
                replace_argument(
                    command(tool, symlink_fixture, root / "symlink.out.json"),
                    "--source-manifest",
                    str(link),
                ),
                "symlink input",
            )

        output_fixture = create_fixture(root / "symlink-output")
        real_output_parent = root / "real-output-parent"
        real_output_parent.mkdir()
        output_parent_link = root / "output-parent-link"
        try:
            output_parent_link.symlink_to(real_output_parent, target_is_directory=True)
        except OSError:
            pass
        else:
            expect_failure(
                command(tool, output_fixture, output_parent_link / "collection.json"),
                "symlink output parent",
            )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
