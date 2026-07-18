# M1.12 GitHub Attested Promotion Collection

## Goal

Implement a nonpublishing GitHub Actions promotion-evidence workflow for repository
`barning2grace-hash/aibc-product`. The workflow must build the exact Release profile set,
transport each install manifest by immutable current-run artifact ID, bind the complete set and
current `run_id`/`run_attempt` into a strict collection record, create a GitHub artifact
attestation only after the `release` environment gate, and immediately verify that exact record
against the repository, workflow, source revision, ref, and GitHub-hosted runner policy.

The implementation baseline is commit `61dcaf0` on branch `feat/m1-image-foundations`.

## Non-goals

- Do not publish, upload a release asset, create a GitHub Release, push, tag, deploy, or change a
  package registry.
- Do not clear any release-readiness blocker merely because the workflow exists locally.
- Do not claim remote CI, environment protection, attestation generation, or verification passed
  until the workflow actually runs in `barning2grace-hash/aibc-product`.
- Do not configure GitHub branch protection, environment reviewers, repository settings, remote
  credentials, tokens, or secrets from this checkout.
- Do not add signing keys or long-lived credentials.
- Do not change the public C ABI, plugin ABI, export lists, CLI/Worker/MCP protocols, production
  runtime behavior, or production dependencies.
- Do not implement any barcode algorithm, image-file decoder, ROI/orientation/span behavior,
  workspace/trace behavior, Worker 1.1, or MCP 1.1.

## Inputs and authority

Owner-approved inputs received on 2026-07-18:

- repository: `barning2grace-hash/aibc-product` (owner identity corrected on 2026-07-18);
- authority: GitHub Actions artifact attestations;
- protected scope: `main` plus `release` environment;
- review: one required approver;
- Windows MinGW producer: authorized at a fixed, fail-closed version; and
- evidence acceptance: only artifacts and collection data from the same commit and current
  workflow run attempt.

Normative repository inputs:

- `AGENTS.md`, `PLANS.md`, `docs/SECURITY.md`, `docs/QUALITY_GATES.md`;
- `docs/PACKAGING_AND_LICENSE_READINESS.md`;
- `docs/adr/0002-promotion-evidence-authority.md`;
- `docs/plans/20260718-m1-11-evidence-authority.md`;
- `packaging/release-policy.v1.json` and `schemas/release/`;
- `tools/create_install_manifest.py`, `tools/create_source_revision_manifest.py`, and
  `tools/check_release_readiness.py`; and
- `.github/workflows/native.yml` and `.github/workflows/policy-mcp.yml`.

Reviewed upstream facts:

- GitHub attestations bind subject digests to GitHub Actions identity using short-lived
  Sigstore-issued certificates and require verification to provide security value.
- `actions/attest` v4 requires job-scoped `id-token: write`, `attestations: write`, and
  `artifact-metadata: write`; no producer job receives those permissions.
- GitHub CLI supports repository, signer workflow/digest, source digest/ref, predicate type, and
  self-hosted-runner denial constraints.
- A GitHub environment referenced by a job enforces repository-configured required reviewers;
  reviewer configuration itself is external state and cannot be proven by the workflow file.

## Constraints

- Clean-room: no prohibited barcode project access, identifiers, code, tests, data, naming, tables,
  or structure.
- Security:
  - workflow trigger is `workflow_dispatch` only;
  - every job rejects a repository/ref mismatch;
  - producer jobs use only `contents: read` and upload one unarchived manifest each;
  - aggregator uses exact artifact IDs exported by the three jobs in the current run attempt;
  - the collection record includes current repository, workflow ref, revision, run ID, run attempt,
    source-manifest digest, readiness-result digest, policy/manifest-set digests, artifact IDs, and
    artifact/manifest digests plus every producer's stored run ID, run attempt, and revision;
  - artifact digest must equal the downloaded install-manifest digest and the checker-reported
    profile digest;
  - attestation happens only in the `release` environment job;
  - verification constrains `barning2grace-hash/aibc-product`, the exact workflow path,
    `refs/heads/main`, the current source/signer digest, SLSA provenance v1, and GitHub-hosted
    runners;
  - unsupported versions, path ambiguity, duplicate keys, duplicate/missing/extra profiles,
    mismatched digests, stale records, and malformed inputs fail closed; and
  - stdout from repository tools remains protocol-clean.
- Dependencies:
  - no native or MCP production dependency changes;
  - external actions use immutable full commit SHAs;
  - the verifier uses GitHub CLI 2.94.0 downloaded from the official immutable release and checked
    against SHA-256
    `a757f1ba6db18f4de8cbadb244843a5f89bc75b5e7c6fc127d2bd77fbd12ed62`;
  - MinGW uses the `windows-2022` image's preinstalled x86-64 GCC 12.2.0 and hard-fails on version or
    path drift; no compiler package is downloaded dynamically; and
  - unresolved MinGW runtime redistribution remains blocked and runtime DLLs are not bundled.
- Portability: exact profiles remain `linux-x86_64`, `windows-mingw-x86_64`, and
  `windows-msvc-x86_64`; platform contents and ABI facts are not forced equal.

## Proposed design

### Promotion collection record

Add a strict `aibc-github-promotion-collection` v1 JSON schema and a dependency-free generator. The
generator consumes only regular, non-reparse input files through stable bounded snapshots and
creates a new output without overwriting an existing path. It validates the source manifest,
blocked v1.1 readiness result, exact complete manifest set, three downloaded install manifests,
three immutable artifact IDs, and digest equality before emitting canonical JSON.

The record is not trusted merely because it exists. Trust comes from `actions/attest` signing its
exact digest in the reviewed GitHub workflow and `gh attestation verify` enforcing the approved
identity constraints.

### Producer jobs

Three Release jobs build, run CTest/export checks, install to an isolated staging root, generate the
install manifest outside that root, and upload the manifest as a single direct artifact:

- Ubuntu 24.04 GCC for `linux-x86_64`;
- Windows Server 2022 preinstalled MinGW GCC 12.2.0 for `windows-mingw-x86_64`; and
- Windows Server 2022 MSVC for `windows-msvc-x86_64`.

Each job exposes the immutable artifact ID and SHA-256 output to the aggregator. Artifact retention
is seven days. Each producer also exports step-recorded run ID, run attempt, and revision; the
aggregator rejects partial reruns that would mix a prior attempt's successful producer with the
current attempt.

### Attested aggregator

The aggregator depends on all three producer jobs, runs on Ubuntu 24.04, references environment
`release` with `deployment: false`, and is guarded by the exact repository, main ref, manual event,
and current workflow-ref conditions. It downloads by the three exact current-job artifact IDs,
generates the clean source manifest, invokes the existing readiness checker, and requires the
expected blocked v1.1 structural result. It then creates the collection record, attests that file,
downloads and hash-verifies the pinned GitHub CLI, verifies the attestation with the approved
identity flags, and validates that the verified subject digest is the collection file digest.

The workflow uploads no aggregate release artifact and makes no release decision. A successful
remote run will be evidence for a later checker-integration slice; it does not silently reinterpret
the current checker's `provided_untrusted` field.

### Repository settings outside this diff

Before a remote run can be accepted, `barning2grace-hash/aibc-product` must have:

- protected branch `main`;
- environment `release` restricted to protected branches;
- exactly one required reviewer, with self-review disabled; and
- administrator bypass disabled where the GitHub plan supports it.

These are manual GitHub settings. Their absence is a blocker, not a condition the workflow may
assume away.

## File-level plan

- Add `schemas/release/github-promotion-collection.v1.schema.json`.
- Add `tools/create_github_promotion_collection.py`.
- Add `tools/test_create_github_promotion_collection.py` with positive, malformed, boundary,
  duplicate, path, digest, profile, revision, repository/workflow, and run-attempt tests.
- Add `tools/test_promotion_workflow.py` to enforce trigger, repository/ref guard, environment,
  permissions, immutable action pins, exact artifact-ID flow, MinGW version fence, verifier pin,
  identity flags, and nonpublishing behavior.
- Register both tests in `tests/CMakeLists.txt`.
- Add `.github/workflows/promotion-evidence.yml`.
- Update ADR 0002, packaging/readiness, quality gates, repository layout, and CI dependency/license
  documentation.
- Update this Execution Plan and Outcome.

## Tests and evidence

- Direct generator/schema positive and negative suite.
- Workflow contract test, including mutation fixtures held in memory rather than copied workflow
  files.
- Repository policy and release-readiness suites.
- CMake configure plus policy-labelled CTest.
- Available MSVC and MinGW Release build/CTest regression checks after CMake test registration.
- Current MCP test suite because workflow policy must not affect the service boundary.
- Export allowlists on available local toolchains.
- `git diff --check`, status/stat/name review, action-pin review, forbidden-identifier/secret scan,
  and complete diff review.

Remote GitHub workflow execution, real environment approval, real artifact upload, OIDC issuance,
attestation persistence, and online `gh attestation verify` cannot run without pushing. They must be
reported as not executed.

## Risks and mitigations

- Risk: workflow syntax or hosted-image drift cannot be completely reproduced locally. Mitigation:
  strict contract tests, exact action/tool pins, version fences, and explicit remote-run gate.
- Risk: environment reviewer settings are external and could differ. Mitigation: document exact
  settings and reject promotion evidence until a remote governance audit confirms them.
- Risk: artifact action digest semantics drift. Mitigation: pin upload/download commits, use direct
  single-file artifacts, and require equality among action digest, downloaded bytes, and readiness
  manifest digest.
- Risk: current-run binding is weakened by rerun behavior. Mitigation: producer outputs, downloads,
  collection record, and signed subject all include/use the active run ID and run attempt.
- Risk: trusted workflow can still produce malicious bytes if compromised. Mitigation: main branch
  protection, release approval, exact workflow/source digest verification, fail-closed tests, and
  no automatic publication.
- Risk: MinGW 12.2.0 disappears from `windows-2022`. Mitigation: fail rather than dynamically install
  an unreviewed replacement; upgrades require an explicit pinned-toolchain review.
- Rollback: one isolated workflow/tool/schema/docs diff; no public ABI or runtime migration.

## Milestones

- [x] Commit the reviewed M1.11 authority design as `61dcaf0`.
- [x] Confirm owner governance inputs and review current GitHub official contracts/action SHAs.
- [x] Implement and test the strict promotion collection record.
- [x] Implement and contract-test the three producers and attested aggregator.
- [x] Update authority, dependency, packaging, quality, and repository documentation.
- [x] Run local validation and export audits.
- [x] Review the complete diff and record Outcome without pushing or publishing.

## Outcome

M1.11 was committed at `61dcaf0` with subject
`docs: define promotion evidence authority boundary`. M1.12 was committed locally at `e2a063d`
with subject `ci: add attested promotion evidence collection`. No push, tag, release, deployment,
publication, secret, or repository setting change occurred in that slice. The repository owner
identity was subsequently corrected during M1.13; that additive migration does not rewrite the
M1.12 checkpoint.

Implemented:

- a strict canonical promotion-collection schema and dependency-free generator binding repository,
  workflow ref, main ref, source revision/tree/index digest, run ID/attempt, release-readiness
  result, policy/manifest-set digests, three immutable artifact IDs and digests, and each producer's
  stored run ID/attempt/revision;
- bounded UTF-8/duplicate-key/non-finite parsing, exact profile and context checks, no-overwrite
  output, regular-file/no-link path policy, digest equality, and negative tests including partial
  rerun rejection;
- a manual nonpublishing workflow with Ubuntu GCC, Windows MinGW 12.2.0, and Windows MSVC Release
  producers, followed by a `release`-environment aggregator with minimal attestation permissions;
- exact current-attempt artifact-ID download, blocked-readiness structural inspection, collection
  attestation, pinned GitHub CLI verification, and verified-subject digest comparison; and
- CI dependency/license inventory plus ADR, quality, packaging, layout, and CTest integration
  updates. No public ABI, plugin ABI, runtime, CLI, Worker, MCP, algorithm, image decoder, export
  list, or production dependency changed.

Final successful local commands:

- `python -B tools/check_policy.py --root .` -- passed.
- `python -B tools/test_create_github_promotion_collection.py --tool
  tools/create_github_promotion_collection.py --schema
  schemas/release/github-promotion-collection.v1.schema.json` -- passed with clean stdout/stderr.
- `python -B tools/test_promotion_workflow.py --workflow
  .github/workflows/promotion-evidence.yml` -- passed.
- `npx.cmd --yes prettier@3.6.2 --check .github/workflows/promotion-evidence.yml` -- passed.
- `ctest --test-dir build/msvc-release -C Release --output-on-failure --no-tests=error --timeout
  60` -- 32/32 passed in 80.13 seconds.
- `ctest --test-dir build/mingw-release --output-on-failure --no-tests=error --timeout 60` -- 32/32
  passed in 76.99 seconds.
- `npm.cmd test --prefix services/aibc-mcp` -- 43/43 passed in 19.64 seconds.
- `cmake --build build/msvc-release --config Release --target check-exports` -- passed; SDK 20
  exports and Mock Plugin 1 export.
- `cmake --build build/mingw-release --target check-exports` -- passed; SDK 20 exports and Mock
  Plugin 1 export.
- WSL Clang ASan+UBSan full CTest with the checked local Python test packages on `PYTHONPATH` --
  31/31 passed in 27.64 seconds; the post-review collection/workflow tests then passed 2/2 in 1.60
  seconds.
- WSL GCC ASan+UBSan full CTest with the same checked local Python test packages -- 31/31 passed in
  21.94 seconds; the post-review collection/workflow tests then passed 2/2 in 1.60 seconds.

Sanitizer setup deviations were kept visible. The first WSL invocation failed before configuration
because PowerShell expanded a shell variable. A GCC reconfigure then rejected a mismatched Ninja
generator, and the first Clang CTest run passed 26/31 but reported five Python imports against the
old WSL system `jsonschema`, not sanitizer or product failures. Installing a venv was unavailable
because `ensurepip`/`python3-venv` and `pip` were absent; no system package was installed. Reusing the
repository's existing locked test-package directory through `PYTHONPATH` produced the clean full
GCC and Clang results above.

Remote GitHub execution remains deliberately not executed. Consequently the repository visibility
and plan capability, protected `main`, actual `release` environment reviewer/self-review/admin
bypass rules, hosted MinGW image path, real artifact upload/download, OIDC issuance, attestation
persistence, and online `gh attestation verify` are not yet evidence. The current readiness checker
still fails closed with `PACKAGE_CONTENT_ATTESTATION_MISSING` and all other independent release
blockers. The next safe task is a separately authorized GitHub governance audit and one manual
protected-main workflow run; acceptance must use the same commit and active run attempt, followed
by review of its bundle and collection before any checker or gate change.
