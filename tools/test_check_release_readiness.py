#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
from collections.abc import Callable, Iterator
from contextlib import contextmanager
from typing import Any

import jsonschema


EXPECTED_BASELINE_BLOCKERS = {
    ("FIRST_PARTY_LICENSE_APPROVAL_MISSING", "global"),
    ("PACKAGE_CONTENT_NOT_CHECKED", "global"),
    ("PROVENANCE_NOT_GENERATED", "global"),
    ("REMOTE_CI_EVIDENCE_MISSING", "global"),
    ("REPRODUCIBILITY_INDEPENDENT_HOST_MISSING", "global"),
    ("SBOM_NOT_GENERATED", "global"),
    ("SIGNATURE_NOT_GENERATED", "global"),
    ("WINDOWS_MINGW_RUNTIME_REDISTRIBUTION_UNRESOLVED", "windows-mingw-x86_64"),
    ("WINDOWS_MSVC_RUNTIME_PREREQUISITE_UNVERIFIED", "windows-msvc-x86_64"),
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def read_json(path: pathlib.Path) -> dict[str, Any]:
    document = json.loads(path.read_text(encoding="utf-8"))
    require(isinstance(document, dict), f"expected object: {path.name}")
    return document


def write_json(path: pathlib.Path, document: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(
        json.dumps(document, indent=2, ensure_ascii=True) + "\n",
        encoding="utf-8",
        newline="\n",
    )


class Harness:
    def __init__(
        self,
        checker: pathlib.Path,
        source_tool: pathlib.Path,
        policy_schema: dict[str, Any],
        result_schema: dict[str, Any],
        promotion_result_schema: dict[str, Any],
        source_schema: dict[str, Any],
    ) -> None:
        self.checker = checker
        self.source_tool = source_tool
        self.policy_validator = jsonschema.Draft202012Validator(policy_schema)
        self.result_validator = jsonschema.Draft202012Validator(result_schema)
        self.promotion_result_validator = jsonschema.Draft202012Validator(
            promotion_result_schema
        )
        self.source_validator = jsonschema.Draft202012Validator(source_schema)

    def run(
        self,
        root: pathlib.Path,
        policy: pathlib.Path,
        expected_exit: int,
        *extra: str,
        root_argument: str | None = None,
        working_directory: pathlib.Path | None = None,
    ) -> tuple[dict[str, Any], str]:
        environment = os.environ.copy()
        environment["PYTHONDONTWRITEBYTECODE"] = "1"
        result = subprocess.run(
            [
                sys.executable,
                "-B",
                str(self.checker),
                "--root",
                root_argument if root_argument is not None else str(root),
                "--policy",
                str(policy),
                *extra,
            ],
            check=False,
            capture_output=True,
            text=True,
            timeout=30,
            env=environment,
            cwd=working_directory,
        )
        require(result.returncode == expected_exit, f"unexpected exit {result.returncode}: {result.stdout}")
        require(result.stderr == "", f"checker wrote stderr: {result.stderr}")
        require(result.stdout.endswith("\n"), "checker output was not newline terminated")
        require(result.stdout.count("\n") == 1, "checker emitted more than one JSON line")
        document = json.loads(result.stdout)
        if document.get("schema_version") == "1.1":
            self.promotion_result_validator.validate(document)
        else:
            self.result_validator.validate(document)
        return document, result.stdout

    def generate_source(
        self, root: pathlib.Path, output: pathlib.Path, version: str = "0.1.0"
    ) -> dict[str, Any]:
        environment = os.environ.copy()
        environment["PYTHONDONTWRITEBYTECODE"] = "1"
        result = subprocess.run(
            [
                sys.executable,
                "-B",
                str(self.source_tool),
                "--root",
                str(root),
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
        )
        require(result.returncode == 0, f"source generation failed: {result.stderr}")
        require(result.stdout == "" and result.stderr == "", "source generation was noisy")
        document = read_json(output)
        self.source_validator.validate(document)
        return document

    def expect_error(
        self,
        root: pathlib.Path,
        policy: pathlib.Path,
        code: str,
        *extra: str,
    ) -> None:
        document, _ = self.run(root, policy, 1, *extra)
        require(document["status"] == "error", "invalid input was not reported as error")
        require(document["error_code"] == code, f"unexpected error code: {document['error_code']}")


def copy_repository_inputs(
    source_root: pathlib.Path, destination: pathlib.Path, policy: dict[str, Any]
) -> pathlib.Path:
    relative_paths = set(policy["sbom"]["inputs"])
    relative_paths.add("packaging/release-policy.v1.json")
    for relative in sorted(relative_paths):
        source = source_root / pathlib.PurePosixPath(relative)
        target = destination / pathlib.PurePosixPath(relative)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    return destination / "packaging" / "release-policy.v1.json"


@contextmanager
def temporary_repository(
    source_root: pathlib.Path, policy: dict[str, Any]
) -> Iterator[tuple[pathlib.Path, pathlib.Path, dict[str, Any]]]:
    with tempfile.TemporaryDirectory(prefix="aibc-readiness-") as temporary:
        root = pathlib.Path(temporary) / "repository"
        root.mkdir()
        document = copy.deepcopy(policy)
        policy_path = copy_repository_inputs(source_root, root, document)
        yield root, policy_path, document


def initialize_git(root: pathlib.Path) -> None:
    environment = os.environ.copy()
    environment["GIT_CONFIG_NOSYSTEM"] = "1"
    for arguments in (
        ("init", "--initial-branch=main"),
        ("config", "user.name", "AIBC Test"),
        ("config", "user.email", "aibc-test@example.invalid"),
        ("add", "--all"),
        ("commit", "-m", "source fixture"),
    ):
        result = subprocess.run(
            ["git", "-C", str(root), *arguments],
            check=False,
            capture_output=True,
            text=True,
            timeout=30,
            env=environment,
        )
        require(result.returncode == 0, f"git {' '.join(arguments)} failed: {result.stderr}")


def mutate_policy(
    source_root: pathlib.Path,
    policy: dict[str, Any],
    harness: Harness,
    expected_code: str,
    mutation: Callable[[pathlib.Path, dict[str, Any]], None],
) -> None:
    with temporary_repository(source_root, policy) as (root, policy_path, document):
        mutation(root, document)
        write_json(policy_path, document)
        harness.expect_error(root, policy_path, expected_code)


def blockers(document: dict[str, Any]) -> set[tuple[str, str]]:
    return {(item["code"], item["scope"]) for item in document["blockers"]}


def canonical_sha256(value: Any) -> str:
    payload = json.dumps(
        value, ensure_ascii=True, sort_keys=True, separators=(",", ":")
    ).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def policy_contract_sha256(policy: dict[str, Any]) -> str:
    sbom = policy["sbom"]
    return canonical_sha256(
        {
            "schema_version": policy["schema_version"],
            "product": policy["product"],
            "license": policy["license"],
            "sbom": {
                "format": sbom["format"],
                "inputs": sbom["inputs"],
                "native_production_dependencies": sbom["native_production_dependencies"],
                "mcp_direct_dependencies": sbom["mcp_direct_dependencies"],
            },
            "common_required_paths": policy["common_required_paths"],
            "common_forbidden_prefixes": policy["common_forbidden_prefixes"],
            "profiles": policy["profiles"],
        }
    )


def source_inputs_sha256(root: pathlib.Path, policy: dict[str, Any]) -> str:
    records = []
    for relative in policy["sbom"]["inputs"]:
        if relative == "packaging/release-policy.v1.json":
            continue
        path = root / pathlib.PurePosixPath(relative)
        records.append({"path": relative, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
    return canonical_sha256(records)


def spdx_id(name: str) -> str:
    return "SPDXRef-Package-" + re.sub(r"[^A-Za-z0-9.-]+", "-", name).strip("-")


def npm_package_name(lock_path: str) -> str:
    if "/node_modules/" in lock_path:
        return lock_path.rsplit("/node_modules/", 1)[1]
    return lock_path.removeprefix("node_modules/")


def npm_spdx_id(lock_path: str, name: str) -> str:
    normalized = re.sub(r"[^A-Za-z0-9.-]+", "-", name).strip("-")
    suffix = hashlib.sha256(lock_path.encode("utf-8")).hexdigest()[:16]
    return f"SPDXRef-Npm-{normalized}-{suffix}"


def resolve_npm_dependency(
    packages: dict[str, Any], source_path: str, dependency_name: str
) -> str:
    base = source_path
    while True:
        candidate = (
            f"{base}/node_modules/{dependency_name}"
            if base
            else f"node_modules/{dependency_name}"
        )
        require(candidate in packages or bool(base), f"unresolved npm dependency: {dependency_name}")
        if candidate in packages:
            return candidate
        marker = base.rfind("/node_modules/")
        base = base[:marker] if marker >= 0 else ""


def spdx_document(root: pathlib.Path, policy: dict[str, Any]) -> dict[str, Any]:
    source_digest = source_inputs_sha256(root, policy)
    contract_digest = policy_contract_sha256(policy)
    packages = [
        {
            "name": "aibc",
            "SPDXID": spdx_id("aibc"),
            "versionInfo": policy["product"]["version"],
            "downloadLocation": "NOASSERTION",
            "filesAnalyzed": False,
            "licenseDeclared": policy["license"]["license_spdx_expression"],
            "licenseConcluded": policy["license"]["license_spdx_expression"],
        }
    ]
    relationships = [
        {
            "spdxElementId": "SPDXRef-DOCUMENT",
            "relationshipType": "DESCRIBES",
            "relatedSpdxElement": spdx_id("aibc"),
        }
    ]
    lock = read_json(root / "services" / "aibc-mcp" / "package-lock.json")
    lock_packages = lock["packages"]
    production = {
        lock_path: entry
        for lock_path, entry in lock_packages.items()
        if lock_path and entry.get("dev") is not True
    }
    package_ids: dict[str, str] = {}
    for lock_path, dependency in sorted(production.items()):
        name = npm_package_name(lock_path)
        package_id = npm_spdx_id(lock_path, name)
        package_ids[lock_path] = package_id
        packages.append(
            {
                "name": name,
                "SPDXID": package_id,
                "versionInfo": dependency["version"],
                "downloadLocation": "NOASSERTION",
                "filesAnalyzed": False,
                "licenseDeclared": dependency["license"],
                "licenseConcluded": dependency["license"],
                "comment": f"npm lock path: {lock_path}",
            }
        )

    visited: set[str] = set()
    pending = [("", name) for name in sorted(lock_packages[""]["dependencies"])]
    while pending:
        source_path, dependency_name = pending.pop()
        target_path = resolve_npm_dependency(lock_packages, source_path, dependency_name)
        relationships.append(
            {
                "spdxElementId": (
                    spdx_id("aibc") if not source_path else package_ids[source_path]
                ),
                "relationshipType": "DEPENDS_ON",
                "relatedSpdxElement": package_ids[target_path],
            }
        )
        if target_path in visited:
            continue
        visited.add(target_path)
        for child_name in sorted(lock_packages[target_path].get("dependencies", {})):
            pending.append((target_path, child_name))
        peer_metadata = lock_packages[target_path].get("peerDependenciesMeta", {})
        for peer_name in sorted(lock_packages[target_path].get("peerDependencies", {})):
            if peer_metadata.get(peer_name, {}).get("optional") is not True:
                pending.append((target_path, peer_name))
    require(visited == set(production), "test SBOM did not cover production lock closure")
    return {
        "spdxVersion": "SPDX-2.3",
        "dataLicense": "CC0-1.0",
        "SPDXID": "SPDXRef-DOCUMENT",
        "name": f"aibc-{policy['product']['version']}",
        "documentNamespace": (
            f"https://spdx.aibc.invalid/aibc-{policy['product']['version']}/{source_digest}"
        ),
        "creationInfo": {
            "created": "2026-07-17T00:00:00Z",
            "creators": ["Tool: aibc-test-only"],
        },
        "packages": packages,
        "relationships": relationships,
        "hasExtractedLicensingInfos": [
            {
                "licenseId": "LicenseRef-Test-Only",
                "extractedText": "Test-only license text for validator coverage.",
            }
        ],
        "comment": (
            f"AIBC source inputs SHA-256: {source_digest}; "
            f"policy contract SHA-256: {contract_digest}"
        ),
    }


def manifest_for(policy: dict[str, Any], profile_id: str) -> dict[str, Any]:
    profile = next(item for item in policy["profiles"] if item["id"] == profile_id)
    paths = sorted(set(policy["common_required_paths"] + profile["required_paths"]))
    symlinks = {item["path"]: item["target"] for item in profile["required_symlinks"]}
    entries: list[dict[str, Any]] = []
    for path in paths:
        if path in symlinks:
            entries.append({"path": path, "type": "symlink", "target": symlinks[path]})
        else:
            entries.append(
                {
                    "path": path,
                    "type": "file",
                    "size": 1,
                    "sha256": hashlib.sha256(b"x").hexdigest(),
                }
            )
    return {
        "schema_version": "1.0",
        "product": "aibc",
        "product_version": policy["product"]["version"],
        "files": entries,
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--checker", required=True, type=pathlib.Path)
    parser.add_argument("--root", required=True, type=pathlib.Path)
    parser.add_argument("--policy", required=True, type=pathlib.Path)
    parser.add_argument("--policy-schema", required=True, type=pathlib.Path)
    parser.add_argument("--result-schema", required=True, type=pathlib.Path)
    parser.add_argument("--promotion-result-schema", required=True, type=pathlib.Path)
    parser.add_argument("--source-schema", required=True, type=pathlib.Path)
    parser.add_argument("--source-tool", required=True, type=pathlib.Path)
    args = parser.parse_args()

    root = args.root.resolve(strict=True)
    checker = args.checker.resolve(strict=True)
    source_tool = args.source_tool.resolve(strict=True)
    policy_path = args.policy.resolve(strict=True)
    policy_schema = read_json(args.policy_schema.resolve(strict=True))
    result_schema = read_json(args.result_schema.resolve(strict=True))
    promotion_result_schema = read_json(args.promotion_result_schema.resolve(strict=True))
    source_schema = read_json(args.source_schema.resolve(strict=True))
    jsonschema.Draft202012Validator.check_schema(policy_schema)
    jsonschema.Draft202012Validator.check_schema(result_schema)
    jsonschema.Draft202012Validator.check_schema(promotion_result_schema)
    jsonschema.Draft202012Validator.check_schema(source_schema)
    harness = Harness(
        checker,
        source_tool,
        policy_schema,
        result_schema,
        promotion_result_schema,
        source_schema,
    )
    policy = read_json(policy_path)
    harness.policy_validator.validate(policy)
    for unsafe_path in (
        "../outside",
        "LICENSE:approval",
        "src./private.cpp",
        "bin/runtime.dll.",
        "name with space",
        "CON/file",
    ):
        unsafe_shape = copy.deepcopy(policy)
        unsafe_shape["sbom"]["inputs"][0] = unsafe_path
        require(
            list(harness.policy_validator.iter_errors(unsafe_shape)),
            f"policy schema accepted unsafe path: {unsafe_path}",
        )

    future_policy_shape = copy.deepcopy(policy)
    future_policy_shape["license"] = {
        "status": "approved",
        "license_file": "LICENSE",
        "license_sha256": "0" * 64,
        "approval_file": "packaging/license-approval.v1.json",
        "license_spdx_expression": "LicenseRef-Test-Only",
    }
    future_policy_shape["sbom"]["status"] = "generated"
    future_policy_shape["sbom"]["artifact_file"] = "artifacts/aibc.spdx.json"
    future_policy_shape["sbom"]["artifact_sha256"] = "0" * 64
    for gate_name, ready_status in {
        "remote_ci": "verified",
        "reproducibility": "independent_host_verified",
        "signature": "verified",
        "provenance": "verified",
    }.items():
        future_policy_shape["evidence"][gate_name] = {
            "status": ready_status,
            "artifact_file": f"evidence/{gate_name}.json",
            "artifact_sha256": "0" * 64,
        }
    harness.policy_validator.validate(future_policy_shape)

    first, first_text = harness.run(root, policy_path, 2)
    second, second_text = harness.run(root, policy_path, 2)
    relative_root, _ = harness.run(
        root,
        policy_path,
        2,
        root_argument=".",
        working_directory=root,
    )
    require(first_text == second_text, "baseline output is not deterministic")
    require(first["status"] == "blocked", "baseline must remain blocked")
    require(blockers(first) == EXPECTED_BASELINE_BLOCKERS, "baseline blocker set drifted")
    require(relative_root == first, "relative root changed the legacy result")
    for unsafe_absolute in (
        r"\\?\D:\aibc-device-path",
        r"\\.\D:\aibc-device-path",
        r"\??\D:\aibc-device-path",
        r"\\aibc-invalid-host\aibc-share\product",
        r"D:\safe\manifest.json:stream",
        r"D:\safe\NUL.json",
        r"D:\safe\manifest.json.",
    ):
        unsafe_root, _ = harness.run(pathlib.Path(unsafe_absolute), policy_path, 1)
        require(unsafe_root["error_code"] == "UNSAFE_ROOT", "unsafe root was not rejected")
        harness.expect_error(
            root,
            pathlib.Path(unsafe_absolute),
            "UNSAFE_POLICY_PATH",
        )
        harness.expect_error(
            root,
            policy_path,
            "INSTALL_MANIFEST_INVALID",
            "--install-manifest",
            unsafe_absolute,
            "--profile",
            "linux-x86_64",
        )
        harness.expect_error(
            root,
            policy_path,
            "SOURCE_REVISION_EVIDENCE_INVALID",
            "--source-manifest",
            unsafe_absolute,
        )
        harness.expect_error(
            root,
            policy_path,
            "INSTALL_MANIFEST_INVALID",
            "--profile-manifest",
            f"linux-x86_64={unsafe_absolute}",
        )
        harness.expect_error(
            root,
            policy_path,
            "RELEASE_EVIDENCE_INVALID",
            "--evidence",
            f"remote_ci={unsafe_absolute}",
        )
    ready_result_shape = copy.deepcopy(first)
    ready_result_shape["status"] = "ready"
    ready_result_shape["blockers"] = []
    for profile in ready_result_shape["profiles"]:
        profile["status"] = "ready"
        profile["content_checked"] = True
        profile["content_valid"] = True
    harness.result_validator.validate(ready_result_shape)
    invalid_profile_shape = copy.deepcopy(first)
    invalid_profile_shape["profiles"][0]["status"] = "ready"
    require(
        list(harness.result_validator.iter_errors(invalid_profile_shape)),
        "result schema accepted an unchecked ready profile",
    )
    invalid_profile_shape = copy.deepcopy(first)
    invalid_profile_shape["profiles"][0]["content_valid"] = True
    require(
        list(harness.result_validator.iter_errors(invalid_profile_shape)),
        "result schema accepted valid content that was not checked",
    )

    with temporary_repository(root, policy) as (
        promotion_root,
        promotion_policy,
        promotion_document,
    ):
        initialize_git(promotion_root)
        evidence_root = promotion_root.parent / "promotion-inputs"
        evidence_root.mkdir()
        source_path = promotion_root.parent / "source-revision.json"
        source_state = harness.generate_source(promotion_root, source_path)

        source_only, _ = harness.run(
            promotion_root,
            promotion_policy,
            2,
            "--source-manifest",
            str(source_path),
        )
        require(source_only["schema_version"] == "1.1", "promotion schema was not selected")
        require(source_only["source"]["status"] == "verified", "source was not verified")
        require(
            ("SOURCE_REVISION_EVIDENCE_MISSING", "global") not in blockers(source_only),
            "verified source remained blocked as missing",
        )
        require(
            ("PACKAGE_CONTENT_NOT_CHECKED", "global") in blockers(source_only),
            "source-only promotion lost the package blocker",
        )
        require(source_only["manifest_set"]["trust"] == "none", "empty set gained trust")

        manifest_paths: dict[str, pathlib.Path] = {}
        for profile in promotion_document["profiles"]:
            profile_id = profile["id"]
            path = evidence_root / f"{profile_id}.json"
            write_json(path, manifest_for(promotion_document, profile_id))
            manifest_paths[profile_id] = path

        partial, _ = harness.run(
            promotion_root,
            promotion_policy,
            2,
            "--source-manifest",
            str(source_path),
            "--install-manifest",
            str(manifest_paths["linux-x86_64"]),
            "--profile",
            "linux-x86_64",
        )
        require(partial["manifest_set"]["status"] == "partial", "single profile was not partial")
        require(
            partial["manifest_set"]["trust"] == "provided_untrusted"
            and partial["manifest_set"]["profile_count"] == 1
            and partial["manifest_set"]["sha256"] is None,
            "partial manifest-set contract drifted",
        )

        aggregate_arguments: list[str] = ["--source-manifest", str(source_path)]
        for profile_id in sorted(manifest_paths):
            aggregate_arguments.extend(
                ["--profile-manifest", f"{profile_id}={manifest_paths[profile_id]}"]
            )
        aggregate, aggregate_text = harness.run(
            promotion_root,
            promotion_policy,
            2,
            *aggregate_arguments,
        )
        require(aggregate["manifest_set"]["status"] == "complete", "set was incomplete")
        require(
            aggregate["manifest_set"]["trust"] == "provided_untrusted",
            "self-declared manifests gained authority",
        )
        invalid_complete_trust = copy.deepcopy(aggregate)
        invalid_complete_trust["manifest_set"]["trust"] = "none"
        require(
            list(
                harness.promotion_result_validator.iter_errors(
                    invalid_complete_trust
                )
            ),
            "promotion schema accepted a complete manifest set without trust state",
        )
        require(
            aggregate["manifest_set"]["profile_count"] == 3,
            "aggregate profile count drifted",
        )
        require(
            ("PACKAGE_CONTENT_NOT_CHECKED", "global") not in blockers(aggregate),
            "complete structural set remained unchecked",
        )
        require(
            ("PACKAGE_CONTENT_ATTESTATION_MISSING", "global") in blockers(aggregate),
            "untrusted aggregate cleared package authority",
        )
        require(
            all(profile["content_checked"] and profile["content_valid"] for profile in aggregate["profiles"]),
            "valid aggregate did not check every profile",
        )

        manifest_only_arguments: list[str] = []
        for profile_id in sorted(manifest_paths):
            manifest_only_arguments.extend(
                ["--profile-manifest", f"{profile_id}={manifest_paths[profile_id]}"]
            )
        missing_source, _ = harness.run(
            promotion_root,
            promotion_policy,
            2,
            *manifest_only_arguments,
        )
        require(missing_source["source"]["status"] == "missing", "missing source was verified")
        require(
            ("SOURCE_REVISION_EVIDENCE_MISSING", "global") in blockers(missing_source),
            "promotion without source lost its source blocker",
        )

        reordered_arguments = ["--source-manifest", str(source_path)]
        for profile_id in sorted(manifest_paths, reverse=True):
            reordered_arguments.extend(
                ["--profile-manifest", f"{profile_id}={manifest_paths[profile_id]}"]
            )
        _, reordered_text = harness.run(
            promotion_root,
            promotion_policy,
            2,
            *reordered_arguments,
        )
        require(aggregate_text == reordered_text, "manifest ordering changed the result")

        harness.expect_error(
            promotion_root,
            promotion_policy,
            "PROFILE_MANIFEST_SET_INVALID",
            "--source-manifest",
            str(source_path),
            "--profile-manifest",
            f"linux-x86_64={manifest_paths['linux-x86_64']}",
        )
        harness.expect_error(
            promotion_root,
            promotion_policy,
            "PROFILE_MANIFEST_SET_INVALID",
            *aggregate_arguments,
            "--profile-manifest",
            f"linux-x86_64={manifest_paths['linux-x86_64']}",
        )
        harness.expect_error(
            promotion_root,
            promotion_policy,
            "PROFILE_MANIFEST_SET_INVALID",
            "--profile-manifest",
            f"unknown={manifest_paths['linux-x86_64']}",
        )

        original_digest = aggregate["manifest_set"]["sha256"]
        tampered_path = manifest_paths["linux-x86_64"]
        tampered_path.write_text(
            tampered_path.read_text(encoding="utf-8") + " ",
            encoding="utf-8",
            newline="\n",
        )
        tampered, _ = harness.run(
            promotion_root,
            promotion_policy,
            2,
            *aggregate_arguments,
        )
        require(
            tampered["manifest_set"]["sha256"] != original_digest,
            "manifest byte tamper did not change the set digest",
        )

        external_path = evidence_root / "remote-ci-evidence.json"
        external_document = {
            "schema_version": "1.0",
            "kind": "remote_ci",
            "product": "aibc",
            "product_version": "0.1.0",
            "source_revision": source_state["revision"],
            "source_tree": source_state["tree"],
            "source_index_digest_contract": source_state[
                "tracked_files_digest_contract"
            ],
            "source_index_sha256": source_state["tracked_files_sha256"],
            "source_inputs_sha256": source_inputs_sha256(
                promotion_root, promotion_document
            ),
            "policy_contract_sha256": policy_contract_sha256(promotion_document),
            "manifest_set_digest_contract": "aibc-profile-manifest-set-v1-sha256",
            "manifest_set_sha256": tampered["manifest_set"]["sha256"],
            "subject_sha256": tampered["manifest_set"]["sha256"],
            "result": "passed",
        }
        write_json(external_path, external_document)
        external, _ = harness.run(
            promotion_root,
            promotion_policy,
            2,
            *aggregate_arguments,
            "--evidence",
            f"remote_ci={external_path}",
        )
        require(
            external["evidence"]["remote_ci"] == "provided_untrusted",
            "external evidence trust label drifted",
        )
        require(
            ("REMOTE_CI_EVIDENCE_MISSING", "global") in blockers(external),
            "untrusted external evidence cleared the gate",
        )
        external_document["source_revision"] = "0" * len(source_state["revision"])
        write_json(external_path, external_document)
        harness.expect_error(
            promotion_root,
            promotion_policy,
            "RELEASE_EVIDENCE_INVALID",
            *aggregate_arguments,
            "--evidence",
            f"remote_ci={external_path}",
        )

        invalid_ready = copy.deepcopy(aggregate)
        invalid_ready["status"] = "ready"
        invalid_ready["blockers"] = []
        invalid_ready["evidence"] = {
            name: "verified" for name in invalid_ready["evidence"]
        }
        for profile in invalid_ready["profiles"]:
            profile["status"] = "ready"
        require(
            list(harness.promotion_result_validator.iter_errors(invalid_ready)),
            "promotion schema accepted an untrusted ready manifest set",
        )
        invalid_ready["manifest_set"]["trust"] = "verified"
        require(
            list(harness.promotion_result_validator.iter_errors(invalid_ready)),
            "promotion schema accepted missing governance evidence as ready",
        )
        invalid_ready["license"]["status"] = "approved"
        invalid_ready["sbom"]["status"] = "generated"
        harness.promotion_result_validator.validate(invalid_ready)
        wrong_profile_set = copy.deepcopy(aggregate)
        wrong_profile_set["profiles"][0]["id"] = "unknown"
        require(
            list(harness.promotion_result_validator.iter_errors(wrong_profile_set)),
            "promotion schema accepted an unknown profile result",
        )

    with temporary_repository(root, policy) as (
        stale_root,
        stale_policy,
        _,
    ):
        initialize_git(stale_root)
        stale_source = stale_root.parent / "stale-source.json"
        harness.generate_source(stale_root, stale_source)
        tracked_input = stale_root / "CMakeLists.txt"
        tracked_input.write_text(
            tracked_input.read_text(encoding="utf-8") + "\n",
            encoding="utf-8",
            newline="\n",
        )
        harness.expect_error(
            stale_root,
            stale_policy,
            "SOURCE_REVISION_EVIDENCE_INVALID",
            "--source-manifest",
            str(stale_source),
        )

    def add_unknown_key(_: pathlib.Path, document: dict[str, Any]) -> None:
        document["unknown"] = True

    mutate_policy(root, policy, harness, "POLICY_SCHEMA_INVALID", add_unknown_key)

    def remove_required_path(_: pathlib.Path, document: dict[str, Any]) -> None:
        document["common_required_paths"].remove("include/aibc/aibc.h")

    mutate_policy(root, policy, harness, "POLICY_SCHEMA_INVALID", remove_required_path)

    for unsafe_path in (
        "../outside",
        "LICENSE:approval",
        "src./private.cpp",
        "bin/runtime.dll.",
        "name with space",
        "CON/file",
    ):
        def add_unsafe_input(
            _: pathlib.Path,
            document: dict[str, Any],
            value: str = unsafe_path,
        ) -> None:
            document["sbom"]["inputs"].append(value)
            document["sbom"]["inputs"].sort()

        mutate_policy(root, policy, harness, "SBOM_INPUT_INVALID", add_unsafe_input)

    def drift_package_version(repository: pathlib.Path, _: dict[str, Any]) -> None:
        path = repository / "services" / "aibc-mcp" / "package.json"
        package = read_json(path)
        package["dependencies"]["ajv"] = "8.20.1"
        write_json(path, package)

    mutate_policy(root, policy, harness, "DEPENDENCY_INVENTORY_DRIFT", drift_package_version)

    def drift_lock(repository: pathlib.Path, _: dict[str, Any]) -> None:
        path = repository / "services" / "aibc-mcp" / "package-lock.json"
        lock = read_json(path)
        lock["packages"][""]["dependencies"]["zod"] = "4.4.4"
        write_json(path, lock)

    mutate_policy(root, policy, harness, "DEPENDENCY_LOCK_DRIFT", drift_lock)

    def corrupt_lock_entry(repository: pathlib.Path, _: dict[str, Any]) -> None:
        path = repository / "services" / "aibc-mcp" / "package-lock.json"
        lock = read_json(path)
        lock["packages"]["node_modules/accepts"]["dev"] = "false"
        write_json(path, lock)

    mutate_policy(
        root,
        policy,
        harness,
        "DEPENDENCY_LOCK_DRIFT",
        corrupt_lock_entry,
    )

    def drift_notices(repository: pathlib.Path, _: dict[str, Any]) -> None:
        path = repository / "THIRD_PARTY_NOTICES.md"
        text = path.read_text(encoding="utf-8").replace("`zod` 4.4.3", "`zod` 4.4.4")
        path.write_text(text, encoding="utf-8", newline="\n")

    mutate_policy(root, policy, harness, "THIRD_PARTY_NOTICES_DRIFT", drift_notices)

    def approve_without_evidence(_: pathlib.Path, document: dict[str, Any]) -> None:
        document["license"] = {
            "status": "approved",
            "license_file": "LICENSE",
            "license_sha256": "0" * 64,
            "approval_file": "packaging/license-approval.v1.json",
            "license_spdx_expression": "LicenseRef-Test-Only",
        }

    mutate_policy(root, policy, harness, "LICENSE_EVIDENCE_INVALID", approve_without_evidence)

    def promote_runtime_without_review(_: pathlib.Path, document: dict[str, Any]) -> None:
        runtime = next(
            item for item in document["profiles"] if item["id"] == "windows-mingw-x86_64"
        )["runtime"]
        runtime["ownership"] = "system_prerequisite"
        runtime["status"] = "documented"
        runtime["unresolved_dependencies"] = []
        runtime["blocker_code"] = None

    mutate_policy(root, policy, harness, "POLICY_SCHEMA_INVALID", promote_runtime_without_review)

    def promote_evidence_without_record(_: pathlib.Path, document: dict[str, Any]) -> None:
        document["evidence"]["remote_ci"]["status"] = "verified"

    mutate_policy(
        root,
        policy,
        harness,
        "RELEASE_EVIDENCE_INVALID",
        promote_evidence_without_record,
    )

    def attach_artifact_to_pending(_: pathlib.Path, document: dict[str, Any]) -> None:
        document["evidence"]["remote_ci"]["artifact_file"] = "evidence/remote-ci.json"
        document["evidence"]["remote_ci"]["artifact_sha256"] = "0" * 64

    mutate_policy(
        root,
        policy,
        harness,
        "RELEASE_EVIDENCE_INVALID",
        attach_artifact_to_pending,
    )

    with temporary_repository(root, policy) as (repository, temporary_policy, document):
        (repository / "LICENSE").write_text("Unapproved test text.\n", encoding="utf-8", newline="\n")
        baseline_with_file, _ = harness.run(repository, temporary_policy, 2)
        require(
            ("FIRST_PARTY_LICENSE_APPROVAL_MISSING", "global") in blockers(baseline_with_file),
            "an unapproved LICENSE file changed readiness",
        )

        license_digest = hashlib.sha256((repository / "LICENSE").read_bytes()).hexdigest()
        approval_path = repository / "packaging" / "license-approval.v1.json"
        approval = {
            "schema_version": "1.0",
            "product": "aibc",
            "product_version": "0.1.0",
            "license_file": "LICENSE",
            "license_sha256": license_digest,
            "decision": "approved_for_redistribution",
            "approval_reference": "TEST-ONLY-APPROVAL",
            "license_spdx_expression": "LicenseRef-Test-Only",
        }
        write_json(approval_path, approval)
        document["license"] = {
            "status": "approved",
            "license_file": "LICENSE",
            "license_sha256": license_digest,
            "approval_file": "packaging/license-approval.v1.json",
            "license_spdx_expression": "LicenseRef-Test-Only",
        }
        document["sbom"]["inputs"].extend(
            ["LICENSE", "packaging/license-approval.v1.json"]
        )
        document["sbom"]["inputs"].sort()
        write_json(temporary_policy, document)
        approved, _ = harness.run(repository, temporary_policy, 2)
        require(approved["license"]["status"] == "approved", "approved evidence was ignored")
        require(
            ("FIRST_PARTY_LICENSE_APPROVAL_MISSING", "global") not in blockers(approved),
            "valid test approval remained blocked by the license gate",
        )

        approval["license_spdx_expression"] = "MIT OR"
        document["license"]["license_spdx_expression"] = "MIT OR"
        write_json(approval_path, approval)
        write_json(temporary_policy, document)
        harness.expect_error(repository, temporary_policy, "LICENSE_EVIDENCE_INVALID")
        approval["license_spdx_expression"] = "LicenseRef-Test-Only"
        document["license"]["license_spdx_expression"] = "LicenseRef-Test-Only"
        write_json(approval_path, approval)
        write_json(temporary_policy, document)

        sbom_path = repository / "artifacts" / "aibc.spdx.json"
        write_json(
            sbom_path,
            {
                "spdxVersion": "SPDX-2.3",
                "dataLicense": "CC0-1.0",
                "name": "aibc-0.1.0",
            },
        )
        document["sbom"]["status"] = "generated"
        document["sbom"]["artifact_file"] = "artifacts/aibc.spdx.json"
        document["sbom"]["artifact_sha256"] = hashlib.sha256(sbom_path.read_bytes()).hexdigest()
        write_json(temporary_policy, document)
        harness.expect_error(repository, temporary_policy, "SBOM_EVIDENCE_INVALID")

        complete_sbom = spdx_document(repository, document)
        write_json(sbom_path, complete_sbom)
        document["sbom"]["artifact_sha256"] = hashlib.sha256(sbom_path.read_bytes()).hexdigest()
        write_json(temporary_policy, document)
        sbom_accepted, _ = harness.run(repository, temporary_policy, 2)
        require(
            ("SBOM_NOT_GENERATED", "global") not in blockers(sbom_accepted),
            "complete production-closure SPDX evidence was rejected",
        )

        missing_license_text = copy.deepcopy(complete_sbom)
        missing_license_text.pop("hasExtractedLicensingInfos")
        write_json(sbom_path, missing_license_text)
        document["sbom"]["artifact_sha256"] = hashlib.sha256(sbom_path.read_bytes()).hexdigest()
        write_json(temporary_policy, document)
        harness.expect_error(repository, temporary_policy, "SBOM_EVIDENCE_INVALID")

        incomplete_inventory = copy.deepcopy(complete_sbom)
        transitive_index = next(
            index
            for index, package in enumerate(incomplete_inventory["packages"])
            if package["name"] not in {
                "aibc",
                "@modelcontextprotocol/sdk",
                "ajv",
                "zod",
            }
        )
        incomplete_inventory["packages"].pop(transitive_index)
        write_json(sbom_path, incomplete_inventory)
        document["sbom"]["artifact_sha256"] = hashlib.sha256(sbom_path.read_bytes()).hexdigest()
        write_json(temporary_policy, document)
        harness.expect_error(repository, temporary_policy, "SBOM_EVIDENCE_INVALID")

        incomplete_sbom = copy.deepcopy(complete_sbom)
        incomplete_sbom["relationships"].pop()
        write_json(sbom_path, incomplete_sbom)
        document["sbom"]["artifact_sha256"] = hashlib.sha256(sbom_path.read_bytes()).hexdigest()
        write_json(temporary_policy, document)
        harness.expect_error(repository, temporary_policy, "SBOM_EVIDENCE_INVALID")

        missing_peer_relation = copy.deepcopy(complete_sbom)
        peer_source = npm_spdx_id(
            "node_modules/express-rate-limit", "express-rate-limit"
        )
        peer_target = npm_spdx_id("node_modules/express", "express")
        peer_relation_index = next(
            index
            for index, relation in enumerate(missing_peer_relation["relationships"])
            if relation
            == {
                "spdxElementId": peer_source,
                "relationshipType": "DEPENDS_ON",
                "relatedSpdxElement": peer_target,
            }
        )
        missing_peer_relation["relationships"].pop(peer_relation_index)
        write_json(sbom_path, missing_peer_relation)
        document["sbom"]["artifact_sha256"] = hashlib.sha256(sbom_path.read_bytes()).hexdigest()
        write_json(temporary_policy, document)
        harness.expect_error(repository, temporary_policy, "SBOM_EVIDENCE_INVALID")

        (repository / "LICENSE").write_text("Tampered.\n", encoding="utf-8", newline="\n")
        harness.expect_error(repository, temporary_policy, "LICENSE_EVIDENCE_INVALID")

    with temporary_repository(root, policy) as (repository, temporary_policy, document):
        link_target = repository / "THIRD_PARTY_NOTICES.md"
        original = link_target.read_text(encoding="utf-8")
        link_target.unlink()
        outside = repository.parent / f"{repository.name}-outside-notices.md"
        outside.write_text(original, encoding="utf-8", newline="\n")
        try:
            os.symlink(outside, link_target)
        except OSError:
            link_target.write_text(original, encoding="utf-8", newline="\n")
        else:
            harness.expect_error(repository, temporary_policy, "SBOM_INPUT_INVALID")
        finally:
            try:
                outside.unlink()
            except OSError:
                pass

    with temporary_repository(root, policy) as (repository, temporary_policy, document):
        manifest = manifest_for(document, "linux-x86_64")
        manifest_path = repository / "install-manifest.json"
        write_json(manifest_path, manifest)
        valid, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            not any(
                code.startswith("PACKAGE_") and scope == "linux-x86_64"
                for code, scope in blockers(valid)
            ),
            "valid install manifest had selected-profile package blockers",
        )
        require(
            ("PACKAGE_CONTENT_NOT_CHECKED", "windows-mingw-x86_64") in blockers(valid)
            and ("PACKAGE_CONTENT_NOT_CHECKED", "windows-msvc-x86_64") in blockers(valid),
            "unchecked profiles were not kept blocked",
        )
        linux_result = next(item for item in valid["profiles"] if item["id"] == "linux-x86_64")
        require(linux_result["content_checked"], "profile content was not marked checked")
        require(linux_result["content_valid"], "profile content was not marked valid")

        missing = copy.deepcopy(manifest)
        missing["files"].pop()
        write_json(manifest_path, missing)
        missing_result, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("PACKAGE_REQUIRED_PATH_MISSING", "linux-x86_64") in blockers(missing_result),
            "missing installed content was accepted",
        )

        forbidden_runtime = copy.deepcopy(manifest)
        forbidden_runtime["files"].append(
            {
                "path": "lib64/libstdc++.so.6",
                "type": "file",
                "size": 1,
                "sha256": hashlib.sha256(b"x").hexdigest(),
            }
        )
        forbidden_runtime["files"].sort(key=lambda item: item["path"])
        write_json(manifest_path, forbidden_runtime)
        forbidden_runtime_result, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("PACKAGE_FORBIDDEN_PATH_PRESENT", "linux-x86_64")
            in blockers(forbidden_runtime_result),
            "forbidden external runtime was accepted",
        )

        wrong_product = copy.deepcopy(manifest)
        wrong_product["product"] = "not-aibc"
        write_json(manifest_path, wrong_product)
        wrong_product_result, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("PACKAGE_PRODUCT_MISMATCH", "linux-x86_64") in blockers(wrong_product_result),
            "manifest product drift was accepted",
        )

        forbidden = copy.deepcopy(manifest)
        forbidden["files"].append(
            {
                "path": "src/private.cpp",
                "type": "file",
                "size": 0,
                "sha256": hashlib.sha256(b"").hexdigest(),
            }
        )
        forbidden["files"].sort(key=lambda item: item["path"])
        write_json(manifest_path, forbidden)
        forbidden_result, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("PACKAGE_FORBIDDEN_PREFIX_PRESENT", "linux-x86_64") in blockers(forbidden_result),
            "forbidden installed content was accepted",
        )

        duplicate = copy.deepcopy(manifest)
        duplicate["files"].append(copy.deepcopy(duplicate["files"][0]))
        duplicate["files"].sort(key=lambda item: item["path"])
        write_json(manifest_path, duplicate)
        harness.expect_error(
            repository,
            temporary_policy,
            "INSTALL_MANIFEST_INVALID",
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )

        windows_manifest = manifest_for(document, "windows-msvc-x86_64")
        duplicate_case_entry = copy.deepcopy(
            next(item for item in windows_manifest["files"] if item["path"] == "bin/aibc.dll")
        )
        duplicate_case_entry["path"] = "bin/AIBC.dll"
        windows_manifest["files"].append(duplicate_case_entry)
        windows_manifest["files"].sort(key=lambda item: item["path"])
        write_json(manifest_path, windows_manifest)
        harness.expect_error(
            repository,
            temporary_policy,
            "INSTALL_MANIFEST_INVALID",
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "windows-msvc-x86_64",
        )

        for target in ("inside//target", "C:outside", "target:stream", "NUL", "runtime.dll."):
            unsafe_target = copy.deepcopy(manifest)
            unsafe_target["files"][0] = {
                "path": unsafe_target["files"][0]["path"],
                "type": "symlink",
                "target": target,
            }
            write_json(manifest_path, unsafe_target)
            harness.expect_error(
                repository,
                temporary_policy,
                "INSTALL_MANIFEST_INVALID",
                "--install-manifest",
                str(manifest_path),
                "--profile",
                "linux-x86_64",
            )

        wrong_symlink = copy.deepcopy(manifest)
        symlink_entry = next(
            item for item in wrong_symlink["files"] if item["path"] == "lib/libaibc.so"
        )
        symlink_entry["target"] = "libaibc.so.0.1.0"
        write_json(manifest_path, wrong_symlink)
        wrong_symlink_result, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("PACKAGE_REQUIRED_TYPE_MISMATCH", "linux-x86_64")
            in blockers(wrong_symlink_result),
            "wrong Linux shared-library symlink was accepted",
        )

        empty_required = copy.deepcopy(manifest)
        regular_entry = next(item for item in empty_required["files"] if item["type"] == "file")
        regular_entry["size"] = 0
        regular_entry["sha256"] = hashlib.sha256(b"").hexdigest()
        write_json(manifest_path, empty_required)
        empty_result, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("PACKAGE_REQUIRED_TYPE_MISMATCH", "linux-x86_64") in blockers(empty_result),
            "empty required file was accepted",
        )

        write_json(manifest_path, manifest)
        harness.expect_error(
            repository,
            temporary_policy,
            "UNKNOWN_PROFILE",
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "unknown",
        )
        harness.expect_error(
            repository,
            temporary_policy,
            "INVALID_ARGUMENTS",
            "--install-manifest",
            str(manifest_path),
        )

    with temporary_repository(root, policy) as (repository, temporary_policy, document):
        manifest = manifest_for(document, "linux-x86_64")
        manifest_path = repository / "install-manifest.json"
        write_json(manifest_path, manifest)
        manifest_digest = hashlib.sha256(manifest_path.read_bytes()).hexdigest()
        evidence_path = repository / "evidence" / "remote-ci.json"
        evidence = {
            "schema_version": "1.0",
            "kind": "remote_ci",
            "product": "aibc",
            "product_version": "0.1.0",
            "profile": "linux-x86_64",
            "source_inputs_sha256": source_inputs_sha256(repository, document),
            "policy_contract_sha256": policy_contract_sha256(document),
            "install_manifest_sha256": manifest_digest,
            "subject_sha256": manifest_digest,
            "result": "passed",
        }
        write_json(evidence_path, evidence)
        document["evidence"]["remote_ci"] = {
            "status": "verified",
            "artifact_file": "evidence/remote-ci.json",
            "artifact_sha256": hashlib.sha256(evidence_path.read_bytes()).hexdigest(),
        }
        write_json(temporary_policy, document)
        bound, _ = harness.run(
            repository,
            temporary_policy,
            2,
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )
        require(
            ("REMOTE_CI_EVIDENCE_MISSING", "global") not in blockers(bound),
            "bound remote-CI evidence was ignored",
        )
        manifest["product_version"] = "0.1.1"
        write_json(manifest_path, manifest)
        harness.expect_error(
            repository,
            temporary_policy,
            "RELEASE_EVIDENCE_INVALID",
            "--install-manifest",
            str(manifest_path),
            "--profile",
            "linux-x86_64",
        )

    with temporary_repository(root, policy) as (repository, temporary_policy, document):
        deep_manifest = repository / "deep-manifest.json"
        deep_manifest.write_text("[" * 5000 + "0" + "]" * 5000, encoding="utf-8")
        harness.expect_error(
            repository,
            temporary_policy,
            "INSTALL_MANIFEST_INVALID",
            "--install-manifest",
            str(deep_manifest),
            "--profile",
            "linux-x86_64",
        )

        real_directory = repository / "real-manifest-parent"
        real_directory.mkdir()
        real_manifest = real_directory / "manifest.json"
        write_json(real_manifest, manifest_for(document, "linux-x86_64"))
        linked_directory = repository / "linked-manifest-parent"
        try:
            os.symlink(real_directory, linked_directory, target_is_directory=True)
        except OSError:
            pass
        else:
            harness.expect_error(
                repository,
                temporary_policy,
                "INSTALL_MANIFEST_INVALID",
                "--install-manifest",
                str(linked_directory / "manifest.json"),
                "--profile",
                "linux-x86_64",
            )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
