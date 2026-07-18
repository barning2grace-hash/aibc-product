# M1.10 Source-Bound Promotion Evidence Execution Plan

## Goal

Extend the M1.9 fail-closed release-readiness tooling from single-profile inspection to a
source-bound, three-profile promotion input contract. A promotion invocation must be able to prove
which clean tracked Git revision was inspected, validate exactly one install manifest for every
declared platform profile, compute one deterministic manifest-set digest, and bind any externally
supplied CI/reproducibility/signature/provenance records to that source and manifest set.

The anchor is M1.9 checkpoint `c45e88e0f61dfc2a933dc5f135d2b90e18334bc7`. The current repository
must remain release-blocked; this slice creates engineering evidence plumbing, not legal or
publication authority.

## Non-goals

- No license selection, license text, legal conclusion, approval record, runtime redistribution
  decision, or removal of the existing Windows runtime blockers.
- No archive, installer, CPack generator, compiler-runtime copy, SBOM generation, signing,
  provenance generation, tag, push, PR, upload, deployment, publication, or release.
- No public/plugin ABI, export, product version, native runtime, CLI/Worker/MCP protocol, fixture,
  image behavior, production dependency, network capability, or barcode algorithm change.
- No claim that a locally generated source manifest is independent provenance or proves that a
  binary was built from that source. Independent CI/reproducibility/signature/provenance evidence
  remains separately required.
- No weakening or replacement of the M1.9 single-profile inspection interface.

## Inputs and authority

- M1.9 checkpoint `c45e88e0f61dfc2a933dc5f135d2b90e18334bc7` and completed M1.9 Outcome.
- M0 compatibility anchor `19cb05625059d25d66cedc210f8b789cb27e4bdc`.
- `AGENTS.md`, `PLANS.md`, `docs/ARCHITECTURE.md`, `docs/SECURITY.md`,
  `docs/QUALITY_GATES.md`, `docs/REPO_LAYOUT.md`, and
  `docs/PACKAGING_AND_LICENSE_READINESS.md`.
- The current release policy, both release schemas, install-manifest generator, staged-install
  integration, policy CI, and the existing M1.9 negative suite.

## Constraints

- Python production tooling remains standard-library-only. Git is invoked locally with an argument
  vector, `shell=False`, captured output, a fixed timeout, and no network operation.
- Source evidence accepts only the exact repository root, a clean tracked index/worktree, a normal
  commit/tree object ID, stage-zero tracked entries, and a deterministic digest of path, mode, and
  blob ID. Untracked files are explicitly outside the digest and may not be treated as evidence.
- Source, install-manifest, and external evidence paths reject device namespaces, UNC paths,
  symlink/reparse hops, non-regular files, duplicate assignments, unknown profiles/gates, and
  malformed or excessive JSON before use.
- Aggregation requires exactly the canonical Linux GCC-compatible, Windows MinGW, and Windows MSVC
  profiles, once each. A partial or duplicate set is invalid rather than silently downgraded.
- Profile manifests are self-declared structural inputs, not authenticated staged-root evidence.
  A complete set remains `provided_untrusted` and retains
  `PACKAGE_CONTENT_ATTESTATION_MISSING`; only a later reviewed trust mechanism may clear it.
- Existing repository-embedded evidence remains supported only by legacy v1.0 inspection. New
  invocation-supplied evidence avoids a commit-hash/artifact-hash self-reference and is parsed only
  with a verified source manifest and complete profile set, but remains `provided_untrusted` and
  cannot clear a gate until a later policy-authorized digest or cryptographic trust mechanism exists.
- Machine stdout remains one compact JSON line. Expected exit codes remain 0 ready, 1 invalid, and
  2 valid but blocked.

## Proposed design

1. Add `tools/create_source_revision_manifest.py`. It validates a local Git checkout and writes a
   strict manifest containing product/version, full revision and tree IDs, tracked-entry count, and
   a canonical SHA-256 over sorted stage-zero index entries. The output must be outside the source
   root and must not traverse a link/reparse hop.
2. Add a Draft 2020-12 source-manifest schema and a new readiness-result v1.1 schema with `source`,
   `manifest_set`, and per-gate external-evidence status; preserve the strict v1.0 schema and legacy
   output unchanged.
3. Extend `check_release_readiness.py` additively:
   - `--source-manifest <path>` verifies the manifest against the current clean tracked revision;
   - repeated `--profile-manifest <profile>=<path>` requires the exact three-profile set and
     computes a canonical digest over profile ID plus manifest SHA-256;
   - repeated `--evidence <gate>=<path>` validates external evidence bound to revision, tree,
     tracked-entry digest, manifest-set digest, product, and policy contract, reports it as
     `provided_untrusted`, and retains the corresponding blocker.
4. Preserve `--install-manifest` plus `--profile` unchanged for M1.9 inspection. Do not allow legacy
   single-profile and aggregate arguments in one invocation.
5. Add `SOURCE_REVISION_EVIDENCE_MISSING` only to promotion/v1.1 readiness. A valid source manifest
   clears it. Legacy/default v1.0 keeps the exact M1.9 blocker set. A complete aggregate clears the
   structural unchecked-content blocker but retains `PACKAGE_CONTENT_ATTESTATION_MISSING` and cannot
   clear license, SBOM, remote/independent/signature/provenance, or runtime blockers.
6. Update policy CI to generate and verify a clean source manifest before checking the familiar
   blocked baseline. This exercises source binding without claiming the CI evidence gate itself;
   isolated CI jobs do not attempt cross-platform aggregation.

## File-level plan

- `tools/create_source_revision_manifest.py`: deterministic local Git source-manifest generator.
- `tools/test_create_source_revision_manifest.py`: clean/dirty, malformed Git output boundary,
  output-path, link/reparse, device/UNC, duplicate/stage/mode, and determinism tests.
- `tools/check_release_readiness.py`: additive source/aggregate/external-evidence inputs and result.
- `tools/test_check_release_readiness.py`: baseline, aggregate, binding, tamper, duplicate/partial,
  source mismatch, and external-evidence negative tests.
- `schemas/release/source-revision-manifest.v1.schema.json`: strict source evidence schema.
- `schemas/release/release-readiness-result.v1.1.schema.json`: strict promotion result; the existing
  v1.0 schema remains byte-for-byte unchanged.
- `packaging/release-policy.v1.json` and checker constants: require the installed source schema and
  freeze the new missing-source blocker without changing product/ABI versions.
- `tests/CMakeLists.txt`: register source-manifest tests and pass the generator to readiness tests.
- `tests/integration/test_install_tree.py`: explicitly require the installed source-manifest and
  promotion-result schemas while retaining single-profile v1.0 readiness behavior.
- `.github/workflows/policy-mcp.yml`: exercise source generation and source-bound blocked policy.
- `CMakeLists.txt`: no new target; the existing schema-directory install carries the new schema.
- `docs/PACKAGING_AND_LICENSE_READINESS.md`, `docs/QUALITY_GATES.md`, and `docs/REPO_LAYOUT.md`:
  document source/aggregation semantics, external evidence, and remaining trust limits.
- This plan: commands, outcomes, review corrections, residual blockers, and next safe work.

## Tests and evidence

- Generator: clean temporary Git repository succeeds deterministically; tracked staged/unstaged
  changes, missing HEAD/tree, non-stage-zero entries, unsafe output/root/link/device/UNC paths,
  invalid UTF-8, duplicate paths, unsupported modes, oversized output, and Git failure fail closed.
- Source verification: revision/tree/index digest/count/product/version mismatch, dirty tracked
  worktree, stale manifest, symlink/reparse evidence, malformed/deep JSON, and duplicate keys fail.
- Aggregation: exact three-profile success; missing, duplicate, unknown, mismatched, reordered,
  malformed, tampered, and unsafe manifests fail. Manifest-set digest is ordering-independent and
  changes when any profile digest changes.
- External evidence: missing source/set, duplicate/unknown gate, wrong kind/product/version,
  revision/tree/index/policy/set/subject mismatch, malformed path/JSON, and result other than
  `passed` fail. Valid external records remain `provided_untrusted`, retain their blockers, and
  cannot be mistaken for verified repository evidence.
- Legacy single-profile staged-install tests and exact v1.0 blockers remain unchanged. Local
  closeout runs two exact three-profile aggregates: MSVC + MinGW + GCC, then MSVC + MinGW + Clang.
- Run policy/schema tests, complete configured CTest matrices including GCC/Clang ASan+UBSan,
  Worker/CLI/native regressions, MCP type/lint/format/43 tests, and explicit SDK/Mock export audits.
- Run bounded read-only reviews for ABI/MCP, CMake/CI/portability, and security/negative evidence;
  fix findings, review the complete diff, and confirm production-scope zero diff.

## Risks and mitigations

- Git hashes alone do not prove artifact provenance. Label the source manifest as a local binding,
  require independent evidence separately, and never call it a signature or attestation.
- Untracked files are not part of the Git index digest. Require candidate builds to use the named
  committed tree or a clean export; keep binary-to-source provenance as a separate blocker.
- External evidence could be forged locally. This slice therefore never clears a gate from an
  external JSON record; it only makes malformed, replayed, or cross-source reuse detectable. A
  later reviewed trust-root/digest/signature policy is required for verification.
- Multiple manifest arguments can be ambiguous. Use exact `profile=path` assignments, reject every
  duplicate/partial/unknown set, sort by profile ID before hashing, and never infer the host profile.
- Result-schema additions could accidentally relax ready-state invariants. Keep strict
  `additionalProperties: false` and require verified source plus complete valid profiles for ready.
- Rollback is a normal revert of the single M1.10 checkpoint; M1.9 remains the anchor.

## Milestones

- [x] Freeze scope, trust labels, compatibility boundary, and evidence data flow.
- [x] Implement source-manifest generation and verification.
- [x] Implement exact profile aggregation and source-bound external evidence.
- [x] Add schemas, CI, documentation, and negative coverage.
- [x] Pass full local matrices, MCP, exports, policy, and aggregate evidence checks.
- [x] Complete read-only reviews, full diff review, Outcome, and one local checkpoint.

## Outcome

Completed locally on 2026-07-18. The implementation remains release-blocked and makes no public
ABI, native runtime, CLI/Worker/MCP production, dependency, image, or barcode-algorithm change.

Implemented:

- A standard-library-only source manifest generator binds a clean exact Git root to
  `HEAD^{commit}`, `HEAD^{tree}`, and a domain-separated digest of stage-zero regular/executable
  index entries. It rejects dirty tracked state, null or unsupported entries, symlink/gitlink modes,
  `assume-unchanged`, `skip-worktree`, source changes between snapshots, unsafe roots, and unsafe or
  existing outputs. Untracked files remain deliberately outside this identity.
- Promotion readiness v1.1 verifies that source manifest, accepts exactly one manifest for each of
  the three declared profiles, emits per-profile digests plus a domain-separated set digest and
  policy-contract digest, and validates source-bound external gate records from one stable file
  snapshot. Legacy v1.0 output and its exact nine-blocker baseline remain unchanged.
- Self-declared profile manifests and external records are always `provided_untrusted`. A complete
  set clears only structural unchecked-content status and retains
  `PACKAGE_CONTENT_ATTESTATION_MISSING`; external records retain their remote CI,
  reproducibility, signature, or provenance blocker. The v1.1 schema cannot report `ready` without
  approved license, generated SBOM, verified source, authenticated complete set, verified gates,
  and the exact three valid profiles.
- Both new schemas are installed and required by staged-install tests. Policy CI generates a clean
  source manifest, requires its revision to equal `GITHUB_SHA`, and verifies source-bound readiness
  remains blocked. CI does not claim cross-job aggregation.

Final validation commands and results:

- `cmake -S . -B build/<msvc-debug|msvc-release|mingw-debug|mingw-release>` and
  `cmake --build build/<same> --parallel 4`: all four Windows configurations passed.
- `ctest --test-dir build/<same> -C <Debug|Release> --output-on-failure -j 4`: 30/30 in each
  configuration, 120/120 total.
- WSL used the checked local CMake 3.31.8 at
  `build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake` to configure and build
  `wsl-gcc-release`, `wsl-clang-release`, `wsl-gcc-sanitized`, and
  `wsl-clang-sanitized` with `--parallel 4`: all passed.
- WSL CTest used the checked local test packages with
  `PYTHONPATH=build/toolchain/wsl-python` and Clang compatibility runtime with
  `LD_LIBRARY_PATH=build/toolchain/clang18-runtime/root/lib/x86_64-linux-gnu`:
  GCC Release 30/30, Clang Release 30/30, GCC ASan+UBSan 29/29, and Clang ASan+UBSan 29/29;
  118/118 total. Windows plus Linux final CTest total is 238/238.
- `npm run typecheck`, `npm run lint`, `npm run build`, and `npm run format:check` in
  `services/aibc-mcp`: passed. Final `npm test`: 43/43 passed.
- `python -B tools/check_policy.py --root .`, both new direct Python negative suites, schema
  meta-validation, and `git diff --check`: passed.
- `python -B tools/check_exports.py` against MSVC Release, MinGW Release, and Linux GCC Release:
  SDK allowlist 20 symbols and Mock Plugin allowlist 1 symbol on every audited platform.
- A temporary clean validation clone was used because the implementation was intentionally
  uncommitted during review. MSVC + MinGW + GCC aggregation returned exit 2, schema 1.1,
  source `verified`, set `complete`, trust `provided_untrusted`, all three contents structurally
  valid, and set digest `e0c49a54890e2be5ef069d0d85b86d1928d0017797497064292430a8f0225aca`.
  Replacing GCC with Clang produced the same fail-closed state and digest
  `673a95356b95f24af8101f4cc595564b1de53ec64a52a23ddc06d89a4dff2c5f`.

Review corrections:

- Restored legal relative `--root .` handling without weakening Win32 trailing-dot/space,
  reserved-name, ADS, UNC, or device-path rejection.
- Tightened v1.1 `ready` to require approved license and generated SBOM; constrained complete sets
  to `provided_untrusted` or `verified`; required the exact three profile IDs.
- Raised the expanded readiness negative suite timeout from 60 to 120 seconds while retaining job
  timeouts.
- Reused a single bounded file-descriptor snapshot for JSON parsing and hashing to avoid digest/parse
  TOCTOU in install manifests and release evidence.
- ABI/MCP, CMake/CI, and security/negative-evidence read-only final reviews reported no remaining
  actionable finding. Production-scope diff across `include/`, `exports/`, `src/`, `plugins/`,
  `apps/`, and MCP production/package files is empty.

Deviations and limits:

- The first WSL CTest attempt used system `jsonschema` 3.2.0 and failed four schema-dependent tests;
  Clang Release also lacked `libtinfo.so.5`. Re-running with the repository's checked local Python
  test packages and compatibility runtime passed every test. No system package was installed.
- An initial PowerShell aggregate assertion treated an empty pipeline as scalar/null; the checker
  output itself was valid exit 2. Re-running with explicit array materialization validated both
  aggregate sets.
- GitHub Actions was not remotely executed because this task does not push. Its YAML, pinned action
  SHAs, SHA binding, and fail-closed assertions were reviewed locally.
- The source digest excludes untracked files, a local manifest does not prove binary provenance,
  and same-user namespace races require an isolated workspace. No trust root, signed package
  attestation, SBOM, license approval, signature, provenance, or runtime redistribution decision was
  created.

The single local checkpoint uses message `build: bind promotion evidence to source revision`. No
push, tag, archive, publication, or release action is part of this outcome. The next safe task is a
plan-first M1.11 design for authenticated package-content/CI evidence authority and artifact
aggregation; it must remain nonpublishing until trust roots and governance inputs are explicitly
authorized.
