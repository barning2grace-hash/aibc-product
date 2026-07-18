#!/usr/bin/env python3
from __future__ import annotations

import argparse
import pathlib
import re


EXPECTED_ACTIONS = {
    "actions/checkout@11bd71901bbe5b1630ceea73d27597364c9af683": 4,
    "actions/upload-artifact@043fb46d1a93c77aae656e7c1c64a875d1fc6a0a": 3,
    "actions/download-artifact@3e5f45b2cfb9172054b4087a40e8e0b5a5461e7c": 3,
    "actions/attest@59d89421af93a897026c735860bf21b6eb4f7b26": 1,
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def validate(text: str) -> None:
    require(text.startswith("name: promotion-evidence\n\non:\n  workflow_dispatch:\n"), "trigger")
    require("\n  push:" not in text and "\n  pull_request:" not in text, "broad trigger")
    uses = re.findall(r"^\s*- uses: ([^\s#]+)", text, flags=re.MULTILINE)
    require(len(uses) == sum(EXPECTED_ACTIONS.values()), "unexpected action count")
    for action, count in EXPECTED_ACTIONS.items():
        require(uses.count(action) == count, f"action pin mismatch: {action}")
    require(all(re.search(r"@[0-9a-f]{40}$", action) for action in uses), "mutable action")
    require(
        text.count("github.repository == 'barning2grace-hash/aibc-product'") == 4,
        "repository guard",
    )
    require(text.count("github.ref == 'refs/heads/main'") == 4, "ref guard")
    require(text.count("github.event_name == 'workflow_dispatch'") == 4, "event guard")
    require("name: release\n      deployment: false" in text, "release environment")
    require(text.count("contents: read") == 5, "least privilege")
    require(text.count("id-token: write") == 1, "OIDC permission")
    require(text.count("attestations: write") == 1, "attestation permission")
    require(text.count("artifact-metadata: write") == 1, "metadata permission")
    require(text.count("archive: false") == 3, "direct artifact")
    require(text.count("retention-days: 7") == 3, "retention")
    require(text.count("artifact-ids: ${{ needs.") == 3, "artifact id download")
    require(text.count("id: producer-context") == 3, "producer context capture")
    require(
        text.count("producer-run-id: ${{ steps.producer-context.outputs.run-id }}") == 3,
        "producer run id",
    )
    require(
        text.count("producer-run-attempt: ${{ steps.producer-context.outputs.run-attempt }}")
        == 3,
        "producer run attempt",
    )
    require(
        text.count("producer-revision: ${{ steps.producer-context.outputs.revision }}") == 3,
        "producer revision",
    )
    job_env_blocks = re.findall(r"(?m)^    env:\n((?:^      [^\n]*\n)+)", text)
    require(
        all("${{ runner.temp }}" not in block for block in job_env_blocks),
        "runner context in job env",
    )
    require(text.count("- name: Bind runner temp paths") == 4, "runner temp initialization")
    require(text.count("--profile-producer") == 3, "producer binding")
    require(text.count("skip-decompress: true") == 3, "direct download")
    require(text.count("digest-mismatch: error") == 3, "download digest policy")
    require(text.count("12.2.0") == 2 and text.count("windows-2022") == 2, "fixed MinGW")
    require("gh_2.94.0_linux_amd64.tar.gz" in text, "GitHub CLI version")
    require(
        "a757f1ba6db18f4de8cbadb244843a5f89bc75b5e7c6fc127d2bd77fbd12ed62"
        in text,
        "GitHub CLI digest",
    )
    for option in (
        "--repo barning2grace-hash/aibc-product",
        "--signer-workflow "
        "barning2grace-hash/aibc-product/.github/workflows/promotion-evidence.yml",
        '--signer-digest "$GITHUB_SHA"',
        '--source-digest "$GITHUB_SHA"',
        "--source-ref refs/heads/main",
        "--predicate-type https://slsa.dev/provenance/v1",
        "--cert-oidc-issuer https://token.actions.githubusercontent.com",
        "--deny-self-hosted-runners",
        '--bundle "${{ steps.attest.outputs.bundle-path }}"',
    ):
        require(option in text, f"missing verifier constraint: {option}")
    for forbidden in ("gh release", "git push", "docker push", "npm publish", "cmake --install ."):
        require(forbidden not in text, f"publishing operation: {forbidden}")


def expect_mutation_failure(text: str, old: str, new: str, label: str) -> None:
    require(old in text, f"mutation source missing: {label}")
    try:
        validate(text.replace(old, new, 1))
    except AssertionError:
        return
    raise AssertionError(f"mutation survived: {label}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--workflow", required=True, type=pathlib.Path)
    args = parser.parse_args()
    workflow = args.workflow.resolve(strict=True)
    text = workflow.read_text(encoding="utf-8")
    validate(text)
    expect_mutation_failure(text, "workflow_dispatch:", "push:", "trigger")
    expect_mutation_failure(text, "deployment: false", "deployment: true", "environment")
    expect_mutation_failure(text, "archive: false", "archive: true", "archive")
    expect_mutation_failure(text, "id-token: write", "id-token: read", "OIDC")
    expect_mutation_failure(text, "12.2.0", "latest", "MinGW")
    expect_mutation_failure(
        text,
        "      CXX: g++\n    steps:",
        "      CXX: g++\n"
        "      AIBC_STAGE_ROOT: ${{ runner.temp }}/aibc-stage-linux\n"
        "    steps:",
        "job env runner context",
    )
    expect_mutation_failure(text, "--deny-self-hosted-runners", "", "runner policy")
    expect_mutation_failure(
        text,
        "actions/attest@59d89421af93a897026c735860bf21b6eb4f7b26",
        "actions/attest@v4",
        "action pin",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
