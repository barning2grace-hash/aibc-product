# M1.9 Packaging Policy and License Readiness Execution Plan

## Goal

Convert the release blockers identified by M1.8 into an auditable, fail-closed repository contract
without creating a distributable artifact. Define target packaging profiles, required staged-tree
content, runtime prerequisite ownership, first-party license approval evidence, SBOM inputs, and
release gates from checkpoint `f08ba381f0d764907fd04477cf13f8ef58a39591`.

The result must make the current state machine-readable as `blocked`, explain exactly why, and keep
the existing staged-install engineering evidence usable. It must not imply that a package may be
published.

## Non-goals

- No first-party license text, license selection, legal conclusion, redistribution permission, or
  approval record invented by automation.
- No release archive, installer, CPack generator, compiler-runtime copy, SBOM artifact, signature,
  provenance attestation, tag, branch change, push, PR, deployment, or publication.
- No public ABI/header change, product/version bump, protocol/schema behavior change, native
  runtime behavior change, production dependency, network capability, or barcode algorithm.
- No remote CI claim and no conversion of local WSL reproducibility into independent-host evidence.
- No automatic transition from `blocked` to `ready` merely because a file named `LICENSE` appears.

## Inputs and authority

- M1.8 checkpoint `f08ba381f0d764907fd04477cf13f8ef58a39591` and its completed Outcome.
- M0 compatibility anchor `19cb05625059d25d66cedc210f8b789cb27e4bdc`.
- `AGENTS.md`, `PLANS.md`, `docs/ARCHITECTURE.md`, `docs/SECURITY.md`,
  `docs/QUALITY_GATES.md`, and `docs/REPO_LAYOUT.md`.
- M1.8 deterministic install manifests and observed `dumpbin`, `objdump`, and `readelf` dependency
  sets.
- `THIRD_PARTY_NOTICES.md`, the MCP `package.json`/lockfile, existing dependency ADR, export
  allowlists, and checked-in CI workflows.

## Constraints

- The readiness checker is dependency-free Python and emits exactly one compact JSON line to
  stdout. Invalid policy is exit 1; valid but blocked readiness is exit 2; ready is exit 0.
- Current repository state must remain blocked until all mandatory evidence exists and agrees.
- A first-party license requires both a checked license file and explicit approval metadata with a
  matching SHA-256. Presence alone is insufficient.
- Paths in policy and evidence are repository-relative POSIX paths. Reject absolute paths,
  traversal, symlinks/reparse points, duplicates, unknown fields, and missing inputs.
- Package-content checks consume the M1.8 manifest rather than walking an arbitrary install tree.
  They validate required and forbidden paths without trusting payload contents.
- Profiles distinguish Linux x86-64, Windows MSVC x86-64, and Windows MinGW x86-64. They do not
  pretend runtime dependency policy is identical across platforms.
- The Node direct dependency inventory, lockfile root dependency set, and third-party notices must
  remain exactly aligned. A claimed generated SBOM must cover the entire reachable non-development
  lockfile graph, including exact package identity, version, license, lock path, and dependency
  relationships.
- Machine-facing stdout remains protocol-only; tests and diagnostics do not expose environment,
  source roots, user names, or full external paths.

## Proposed design

1. Add a strict machine-readable release policy with product identity, license state, SBOM state,
   evidence gates, direct dependency inventory, and three packaging profiles.
2. Define common and platform-specific staged paths. Linux uses system runtime prerequisites;
   MSVC records the VC/UCRT prerequisite as unverified; MinGW records the three unresolved compiler
   runtime DLLs without copying them.
3. Add JSON Schemas for the policy and readiness result. Keep the checker independent of the schema
   library; tests validate both documents with the existing test-only `jsonschema` dependency.
4. Implement a fail-closed checker that validates policy shape, safe paths, version consistency,
   direct dependency/lockfile/notices alignment, license evidence, SBOM/CI/reproducibility/signature
   gates, and optional install-manifest content.
5. Add positive, negative, boundary, drift, path-escape, and deterministic-output tests. Baseline
   success means the checker reports the exact expected blockers, not that release is ready.
6. Extend the staged-install integration test to validate each real Release MSVC, MinGW, GCC, and
   Clang manifest against its CMake-selected target profile while accepting only the known
   governance and unselected-profile blockers. Debug staged smoke remains active but is not labeled
   as a Release-CRT candidate.
7. Add the blocked-state contract test to policy CI, document the human/legal handoff, run the
   relevant cross-platform CTest/MCP/policy/export gates, review the complete diff, and create one
   local checkpoint.

## File-level plan

- `packaging/release-policy.v1.json`: current release state, profiles, runtime ownership, artifact
  contracts, dependency inventory, SBOM inputs, and evidence gates.
- `schemas/release/release-policy.v1.schema.json`: strict policy schema.
- `schemas/release/release-readiness-result.v1.schema.json`: strict checker-result schema.
- `tools/check_release_readiness.py`: dependency-free policy/readiness and optional manifest check.
- `tools/test_check_release_readiness.py`: baseline, schema, tamper, path, dependency, and content
  negative tests.
- `tests/CMakeLists.txt`: register the policy test and pass readiness inputs into staged installs.
- `tests/integration/test_install_tree.py`: validate the real staged manifest for the active profile.
- `CMakeLists.txt`: install the reviewed packaging/readiness documentation with the staged tree.
- `.github/workflows/policy-mcp.yml`: enforce the expected blocked-state contract in CI.
- `docs/PACKAGING_AND_LICENSE_READINESS.md`: explain profiles, approval evidence, exit codes,
  blockers, runtime prerequisites, and the non-publication boundary.
- `docs/QUALITY_GATES.md` and `docs/REPO_LAYOUT.md`: register the new gate and policy namespace.
- `README.md`: link the packaging/readiness contract without advertising a release artifact.
- This plan: exact commands, results, deviations, residual blockers, and next safe task.

## Tests and evidence

- Policy and result documents validate against Draft 2020-12 schemas.
- Checker output is deterministic, one-line UTF-8 JSON with empty stderr and exact exit codes.
- Baseline reports missing first-party license approval, missing SBOM, missing remote CI evidence,
  local-only reproducibility, missing signature/provenance, and unresolved Windows runtime policy.
- Reject unknown keys, malformed versions/digests, unsafe/duplicate paths, symlinked inputs,
  dependency drift, lockfile drift, notices drift, unapproved license state, hash mismatch, unknown
  profile, malformed manifest, duplicate manifest paths, missing required content, forbidden files,
  and product/version mismatch.
- Real Release staged manifests pass content policy for MSVC, MinGW, GCC, and Clang while release
  status remains blocked. Debug stages keep consumer/CLI/Worker smoke coverage without being
  misclassified against a Release runtime profile.
- Existing C11/C++17 installed consumers, CLI/Worker/Mock smoke, M0 compatibility, ABI/export,
  native schema, Worker negative, MCP 43-test, repository policy, and secret matcher remain green.
- No sanitizer/fuzz rerun is required unless native source or runtime behavior changes; record this
  explicitly rather than claiming unexecuted coverage.
- `git diff --check`, complete `f08ba38..HEAD` review, public ABI/schema separation review, staged
  file review, and post-checkpoint status review.

## Risks and mitigations

- A policy file could falsely mark itself ready. Derive readiness from required evidence and hashes,
  reject internally inconsistent states, and test attempted status-only promotion.
- A package profile could omit a runtime prerequisite. Base profiles on the M1.8 observed dependency
  audit, keep unresolved items blocking, and require explicit reviewed policy changes later.
- A checked license file could be mistaken for legal approval. Require separate approval metadata
  and a matching digest; automation still cannot make the legal decision.
- A hand-authored inventory can omit transitive Node dependencies. Treat the lockfile as the
  transitive source of truth and reject any generated claim that does not exactly cover its
  production closure; actual SBOM generation remains a separately authorized task.
- Release checks could accidentally become a publishing workflow. Add no archive/upload/sign/tag
  action and keep the checker read-only.
- Rollback is a normal revert of the single M1.9 checkpoint; M1.8 remains the anchor.

## Milestones

- [x] Freeze packaging-policy scope and non-publication boundary.
- [x] Add strict policy, schemas, documentation, and fail-closed checker.
- [x] Add negative tests and real staged-manifest profile integration.
- [x] Pass cross-platform policy/install regressions and existing MCP/export gates.
- [x] Review the full diff and record Outcome and blockers.
- [x] Create one local checkpoint and confirm the post-checkpoint worktree.

## Outcome

M1.9 is implemented as a read-only, fail-closed packaging and license-readiness contract. It does
not create or authorize a release. The current policy deterministically returns exit 2 with exactly
nine blockers: first-party license approval, package-content aggregation, SBOM, remote CI,
independent-host reproducibility, signature, provenance, MinGW runtime redistribution, and MSVC
runtime-prerequisite verification.

Implemented evidence and safeguards:

- Three target-derived profiles describe exact required staged paths, Linux SONAME symlinks,
  forbidden private/runtime paths, and platform-specific runtime ownership without pretending that
  MSVC, MinGW, and ELF contents have identical facts.
- License approval requires a separate strict approval record, matching license digest, reviewed
  reference, and a syntactically valid expression from the checker's fail-closed SPDX subset.
- A claimed generated SPDX 2.3 document must exactly cover all 93 reachable non-development npm
  packages and all 160 non-optional dependency/peer relations from the lockfile. Package version,
  license, lock-path-derived ID/comment, AIBC identity, creation metadata, source/policy digests,
  and `LicenseRef-*` extracted text are mandatory.
- Policy, evidence, root, and manifest paths reject traversal, aliases, Windows reserved names,
  ADS, symlink/reparse hops, device namespaces, and UNC paths before unsafe filesystem access.
- Evidence records bind product/version, selected profile, policy contract, source-input set,
  install-manifest digest, subject digest, and a passed result. Pending states may not carry
  artifacts, and verified states may not omit them.
- Debug and unset single-configuration builds retain staged smoke tests but are never promoted as
  Release candidates. Release profile selection uses the CMake target, not the Python host.

Exact validation commands and results:

```text
python -B tools/check_release_readiness.py --root . --policy packaging/release-policy.v1.json
```

Returned one compact JSON line, empty stderr, expected exit 2, and the exact nine-blocker baseline.

```text
python -B tools/test_check_release_readiness.py --checker tools/check_release_readiness.py --root . --policy packaging/release-policy.v1.json --policy-schema schemas/release/release-policy.v1.schema.json --result-schema schemas/release/release-readiness-result.v1.schema.json
python -B tools/check_policy.py --root .
python -B tools/test_check_policy.py --policy tools/check_policy.py
python -B -c "import pathlib,yaml; yaml.safe_load(pathlib.Path('.github/workflows/policy-mcp.yml').read_text(encoding='utf-8')); print('workflow yaml parsed')"
```

All passed. The readiness suite covers deterministic output, strict schemas, dependency and notice
drift, the full npm production closure, missing packages/ordinary/peer relations, SPDX and
`LicenseRef` failures, evidence mismatch, malformed/deep JSON, unsafe Windows/POSIX paths,
symlink/reparse traversal, and staged-manifest required/type/forbidden/product cases.

All configured native builds completed successfully:

```text
cmake --build build/msvc-debug --parallel
cmake --build build/msvc-release --parallel
cmake --build build/mingw-debug --parallel
cmake --build build/mingw-release --parallel
cmake --build build/review-msvc --config Release --parallel
wsl bash -lc "cd /mnt/d/work/aibc_codex_bootstrap/product && /mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/<wsl-gcc-release|wsl-clang-debug|wsl-clang-release|wsl-gcc-sanitized|wsl-clang-sanitized> --parallel"
```

The final CTest run passed 288/288 tests: 29 each in MSVC Debug/Release, MinGW Debug/Release,
Visual Studio multi-config Release, WSL GCC Release, and WSL Clang Debug/Release; 28 each in WSL
GCC and Clang ASan+UBSan configurations. Commands used `--output-on-failure --no-tests=error
--timeout 120`; WSL used the checked build-local Python modules, Clang used the checked local Clang
18 runtime path, and sanitizer runs used leak detection plus halt-on-error ASan/UBSan options.

```text
cd services/aibc-mcp
npm run typecheck
npm run lint
npm run format:check
npm test
```

Typecheck, lint, format, and all 43/43 MCP tests passed. No MCP production source or dependency
file changed in this slice.

Explicit export allowlist reruns passed for MSVC Release, MinGW Release, WSL GCC Release, and WSL
Clang Release using `ctest --test-dir <build> -R abi_exports_sdk --output-on-failure` and the same
command with `abi_exports_plugin`. The SDK allowlist remains exactly 20 current symbols and the Mock
Plugin allowlist remains only `aibc_plugin_query`.

Three bounded read-only reviews covered ABI/MCP, CMake/CI, and security/negative testing. Review
findings were fixed and re-reviewed: target-vs-host profile selection, unset-build-type promotion,
Linux `lib`/`lib64` runtime exclusions, SONAME link types, result-schema ready-state consistency,
evidence binding and state pairs, full lockfile production/peer graph, SPDX extracted licensing
information, manifest alias/reparse handling, deep JSON, and Windows device/UNC rejection. Final
reviewers reported no remaining in-scope actionable issue.

Diff and boundary checks passed:

```text
git diff --check
git diff --name-status f08ba381f0d764907fd04477cf13f8ef58a39591
git diff --stat f08ba381f0d764907fd04477cf13f8ef58a39591
git diff --quiet f08ba381f0d764907fd04477cf13f8ef58a39591 -- include exports src plugins services/aibc-mcp/src services/aibc-mcp/package.json services/aibc-mcp/package-lock.json services/aibc-mcp/release-manifest.json
```

The production-boundary diff is empty. The complete 14-file diff was reviewed; `.codegraph/`
remains unrelated untracked local state and is excluded from the checkpoint.

Deviations and limitations:

- Although native source did not change and the plan did not require another sanitizer/fuzz run,
  both sanitizer configurations and their fixed fuzz-smoke corpus were rerun and passed.
- GitHub Actions configuration was parsed and its local equivalent passed, but no remote CI run is
  claimed because this task does not push.
- No license terms or approval record, SBOM artifact, archive, signature, provenance, installer, or
  release artifact was generated. No legal or redistribution conclusion was inferred.
- `source_inputs_sha256` binds the declared SBOM/policy inputs, not a Git revision or complete source
  tree. A future promotion gate must add reviewed source-revision/tree attestation.
- A single invocation validates one selected install manifest and keeps unselected profiles
  blocked. A future promotion design must define reviewed multi-profile evidence aggregation before
  exit 0 can be meaningful.
- Windows MSVC prerequisite verification and MinGW runtime redistribution ownership remain external
  decisions. M1.9 deliberately does not copy compiler runtimes.

The next safe engineering task is a separate M1.10 plan for source-revision-bound evidence and
multi-profile manifest aggregation. It must remain non-publishing and cannot clear the license or
runtime blockers without explicit human/legal and platform-owner decisions.
