# M2.0 Han Xin Plugin Package Readiness

## Goal

Prepare the next locally testable M2 boundary without pretending that the authorized Han Xin SDK
has been supplied. Add a strict, vendor-neutral plugin-package manifest contract and a fail-closed
integrity checker that binds one regular plugin binary to one bounded manifest. Add the Han Xin SDK
contract-audit intake record and leave it explicitly blocked until the owner supplies the required
headers, libraries, license terms, samples, and interface facts.

This slice must make the eventual M2 adapter easier to review and package while preserving the
current algorithm-free core and the existing explicit plugin-path runtime behavior.

## Non-goals

- Do not implement, simulate, reverse engineer, or infer any Han Xin detection or decoding behavior.
- Do not access prohibited third-party barcode source, tests, names, tables, or control flow.
- Do not invent vendor calling convention, ownership, thread-safety, encoding, geometry, timeout,
  cancellation, version, error, callback, crash, or redistribution facts.
- Do not add vendor headers, libraries, binaries, samples, corpus data, or license text.
- Do not auto-discover plugins or make a self-declared manifest a runtime trust authority.
- Do not change the public C ABI, C++ wrapper, plugin ABI, export lists, CLI/Worker/MCP protocols,
  existing schemas, product version, runtime behavior, production dependencies, or release state.
- Do not merge PR #1, push, dispatch GitHub Actions, approve an environment, publish, tag, or release.
- Do not clear M1.13 or release-readiness blockers.

## Inputs and authority

- `AGENTS.md`, `PLANS.md`, `docs/ARCHITECTURE.md`, `docs/ABI_AND_PLUGIN.md`.
- `docs/SECURITY.md`, `docs/QUALITY_GATES.md`, `docs/REPO_LAYOUT.md`.
- `prompts/02_HANXIN_VERTICAL_SLICE.md`.
- Current source snapshot `ce4cce3dbc0478786a1932f7fa711f6ab022d7a9` from draft PR #1.
- Existing dependency-free release tooling patterns and JSON Schema 2020-12 documents.
- Existing Mock plugin binary for package-integrity integration testing only; its behavior remains
  unchanged and it is not a Han Xin implementation.

The missing authorized Han Xin SDK contract is not an input and therefore remains a hard blocker for
M2 adapter code.

## Constraints

- Clean-room: public work must be independently authored and contain no prohibited implementation
  material.
- ABI: keep `AIBC_ABI_VERSION`, `AIBC_DECODER_PLUGIN_ABI_V1`, structure layouts, exported symbols,
  and plugin table unchanged.
- Security:
  - manifests and binary paths are untrusted;
  - reject duplicate JSON keys, unknown fields, malformed UTF-8, path separators in the declared
    binary filename, symbolic links/reparse points, non-regular files, oversized files, unstable
    snapshots, digest mismatches, unsupported versions, and ambiguous targets;
  - never execute or dynamically load the binary in the checker;
  - stdout is one canonical JSON result on success only; stderr is one deterministic error code;
  - a successful check proves only manifest/binary integrity and strict syntax. Capability,
    licensing, provenance, and runtime claims remain `provided_untrusted` until separately audited.
- Portability: model Windows/Linux and x86-64/ARM64 package targets without requiring a local target
  toolchain. The checker itself must run with Python 3 standard library only.
- Dependencies: no new native, MCP, or checker runtime dependency. Test-only `jsonschema` remains the
  existing pinned test dependency.
- Boundedness: manifest <= 1 MiB, binary <= 1 GiB, bounded strings/arrays/numbers, SHA-256 only.

## Proposed design

### 1. Strict package manifest

Add `schemas/plugin/decoder-plugin-package.v1.schema.json`. One manifest describes exactly one
binary and contains:

- fixed schema/kind and plugin ABI version;
- plugin ID/version/build fingerprint and entry symbol;
- exact binary basename, byte size, SHA-256, OS, architecture, and binary format;
- declared thread model, isolation recommendation, dimensions, payload/symbol/time limits;
- declared pixel formats, symbologies, orientation flag, geometry fidelity, and validation metadata
  fidelity; and
- bounded SDK provenance and redistribution state.

The manifest is a package correlation record. It is not a signature, license grant, capability
proof, runtime conformance result, or loading policy.

### 2. Versioned check result

Add `schemas/plugin/decoder-plugin-package-check-result.v1.schema.json`. The checker reports the
verified manifest and binary digests, identity, target, ABI, and the explicit trust label
`provided_untrusted`. The success status is `integrity_verified`, not `trusted` or `approved`.

### 3. Dependency-free integrity checker

Add `tools/check_plugin_package.py` with:

- descriptor-relative no-follow regular-file reads on POSIX with conservative cross-platform
  fallback checks;
- duplicate-key rejecting JSON parsing;
- explicit validation mirroring the schema;
- exact binary basename/size/SHA-256 binding;
- optional expected plugin ID, symbology, OS, and architecture constraints; and
- deterministic canonical JSON output and bounded error codes.

The checker never imports, inspects, executes, or loads the plugin binary.

### 4. Han Xin contract audit intake

Add `docs/hanxin/SDK_CONTRACT_AUDIT.md` with status `BLOCKED`. Record every required fact from the
approved prompt, the evidence artifact required for each fact, and the acceptance rule. Mark all
vendor-dependent facts `NOT_EVALUATED`; do not infer defaults. Add a bounded intake layout and the
exact stop conditions for future adapter work.

### 5. Tests and documentation

Add schema/tool tests covering a synthetic package and the actual built Mock plugin binary, plus
malformed, duplicate, path, type, range, hash, size, target, expectation, symlink, and unstable-file
cases. Register the suite in CTest. Document the package contract and update repository layout,
plugin ABI, quality gates, and README without changing runtime behavior.

## File-level plan

- Add `schemas/plugin/decoder-plugin-package.v1.schema.json`.
- Add `schemas/plugin/decoder-plugin-package-check-result.v1.schema.json`.
- Add `tools/check_plugin_package.py`.
- Add `tools/test_check_plugin_package.py`.
- Add `docs/PLUGIN_PACKAGE_CONTRACT.md`.
- Add `docs/hanxin/SDK_CONTRACT_AUDIT.md`.
- Update `tests/CMakeLists.txt` to register the checker/schema suite.
- Add `docs/M2_0_OWNER_TEST_GUIDE.md`.
- Update `docs/ABI_AND_PLUGIN.md`, `docs/QUALITY_GATES.md`, `docs/REPO_LAYOUT.md`,
  `docs/SECURITY.md`, and `README.md`.
- Update this plan with exact outcomes, commands, deviations, risks, and the next owner test boundary.

## Tests and evidence

- JSON Schema Draft 2020-12 meta-validation for both new schemas.
- Positive synthetic package and built Mock plugin binary checks.
- Deterministic canonical output and result-schema validation.
- Duplicate/unknown/missing key rejection.
- Invalid UTF-8, JSON depth/size, string, array, integer, enum, and regex boundaries.
- Binary basename traversal/separator rejection.
- Manifest/binary symlink and non-regular-file rejection where the platform supports it.
- Binary size and SHA-256 mismatch rejection.
- Wrong expected plugin ID, symbology, OS, and architecture rejection.
- No binary execution or dynamic loading by static source review.
- CMake configure/build, focused CTest, full available CTest, export checks, MCP tests, policy scan,
  formatting/diff review, and secret/forbidden-material scan.

## Risks and mitigations

- Risk: a manifest can lie about capabilities or license state. Mitigation: result always labels
  claims `provided_untrusted`; future runtime/audit evidence must validate them separately.
- Risk: schema and explicit checker validation drift. Mitigation: tests validate accepted checker
  results against the schema and mutate every field family negatively.
- Risk: time-of-check/time-of-use substitution. Mitigation: stable no-follow reads bind the bytes at
  check time; the checker does not authorize later loading. A future loader integration must open
  and load from the same retained handle or revalidate.
- Risk: cross-platform file semantics differ. Mitigation: conservative regular-file rules and
  platform-specific no-follow/reparse checks; unsupported certainty fails closed.
- Risk: scope drifts into vendor adapter work. Mitigation: the contract audit remains blocked and no
  vendor code or assumptions enter this slice.
- Rollback: remove the additive schemas/tool/tests/docs and CTest registration; runtime and ABI are
  unchanged.

## Milestones

- [x] Freeze M2.0 scope, trust boundary, file plan, and blocker handling.
- [x] Add strict package and check-result schemas.
- [x] Implement the dependency-free integrity checker.
- [x] Add synthetic and built-Mock positive/negative tests and CTest registration.
- [x] Add the blocked Han Xin SDK contract audit and package documentation.
- [x] Run focused and complete available validation, review the diff, and record Outcome.
- [x] Produce a source ZIP for the owner’s large-stage test; do not push or publish.

## Outcome

Completed locally on 2026-07-27 as the M2.0 plugin-package readiness handoff. The source archive is
produced from the final tracked local checkpoint after this plan is recorded; it is not pushed,
merged, tagged, published, or used to dispatch a remote workflow.

### Delivered behavior

- Added strict Draft 2020-12 package-manifest and check-result schemas.
- Added a Python-standard-library checker that validates strict JSON, bounded declarations, exact
  basename/size/SHA-256 binding, target consistency, and bounded caller expectations.
- Added descriptor-relative no-follow path traversal on POSIX and conservative link/reparse checks
  on fallback platforms. The checker reads bytes for hashing only and never maps, imports, executes,
  or dynamically loads a plugin.
- Added deterministic success output with `integrity_verified` and `provided_untrusted`; deterministic
  one-code failures cover malformed input, links, aliases, unstable reads, size/digest drift, target
  mismatches, and invalid expectations.
- Added positive coverage for a synthetic authorized-vendor claim and the actual built Mock plugin,
  plus comprehensive negative and direct short-read tests.
- Added the public package contract, owner test guide, repository/security/ABI/quality documentation,
  and an explicit `BLOCKED` Han Xin SDK contract audit.
- Preserved the C ABI, C++ wrapper, plugin ABI, 20-symbol SDK export set, one-symbol Mock plugin export,
  CLI/Worker protocols, MCP sources, runtime behavior, product version, dependencies, and release
  state.

### Commands and results

- `cmake -S . -B build/m2-readiness -G Ninja -DBUILD_TESTING=ON` — passed.
- `cmake --build build/m2-readiness --parallel 2` — passed.
- `ctest --test-dir build/m2-readiness -R '^unit_plugin_package_checker$' --output-on-failure --no-tests=error`
  — passed.
- `ctest --test-dir build/m2-readiness --output-on-failure --no-tests=error -j2` — 33/33 passed;
  final run completed in 87.39 seconds.
- `cmake --build build/m2-readiness --target check-exports` — passed; SDK 20 symbols, Mock
  plugin 1 symbol.
- `python3 -B tools/check_policy.py --root .` — passed.
- Draft 2020-12 schema meta-validation and accepted-result validation — passed through the focused
  suite and an independent schema check.
- Python bytecode compilation for `tools/check_plugin_package.py` and
  `tools/test_check_plugin_package.py` — passed.
- `git diff --check` — passed.
- Fresh ZIP configure/build with
  `cmake -S <extracted> -B <clean-build> -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release`
  completed all 75 build steps; full CTest passed 33/33 in 118.87 seconds, including
  `integration_install_tree`, and `check-exports` passed with SDK 20 symbols and Mock plugin 1 symbol.

### Validation deviations

- No ASan/UBSan run was required because no C/C++ production or public-header code changed; the full
  existing native/fuzz/ABI/integration suite passed.
- No configured Python formatter or static analyzer is present. Native formatting was not applicable
  because no native source changed; whitespace validation passed with `git diff --check`.
- The first clean ZIP trial intentionally exposed a single-configuration build prerequisite: a Ninja
  build configured without `CMAKE_BUILD_TYPE` passed 32/33 tests but generated `NOCONFIG` install
  metadata, so the Release consumer in `integration_install_tree` could not resolve `AIBC::aibc`.
  README and the owner guide now require `-DCMAKE_BUILD_TYPE=Release`; the archive was regenerated
  and retested from an empty directory. This was a command/documentation correction, not a product
  runtime or ABI defect.
- The optional MCP npm regression could not be recreated in this environment. Two locked
  `npm ci --ignore-scripts` attempts failed while fetching the exact lockfile graph because the
  configured package proxy returned HTTP 503 for `zod-to-json-schema-3.25.2.tgz`; a direct official
  registry attempt then failed DNS resolution with `EAI_AGAIN`. No MCP source, schema, lockfile, or
  release metadata changed, and the native `integration_release_metadata` test passed. The owner
  guide retains the exact locked MCP commands for a network-enabled environment.

### Remaining risks and blockers

- The authorized Han Xin SDK, license terms, platform binaries, interface contract, and owned corpus
  remain absent. `docs/hanxin/SDK_CONTRACT_AUDIT.md` correctly remains `BLOCKED`; no adapter or decoder
  work may begin by guessing those facts.
- Windows reparse-point behavior is implemented conservatively but was not executed on this Linux
  host. The owner should run the supplied focused suite on Windows before accepting a Windows package.
- A successful package check proves only check-time byte correlation and strict syntax. It does not
  prove exports, authenticity, safety, capabilities, provenance, license rights, redistribution, or
  later-loaded bytes. Future runtime integration must retain the verified handle or revalidate at
  load time.
- M1.13 protected-main/independent-approval attestation evidence remains separately blocked and was
  not changed, cleared, dispatched, or simulated by this work.

### Next large-stage boundary

The next owner test is the source ZIP using `docs/M2_0_OWNER_TEST_GUIDE.md`. Actual M2 Han Xin adapter
implementation is a later large stage and requires a private, authorized intake that resolves every
mandatory row in `docs/hanxin/SDK_CONTRACT_AUDIT.md`.

### Owner acceptance and formal-repository synchronization

The owner supplied `aibc-product-m2.0-readiness-20260727.zip` for acceptance and explicitly
authorized synchronization to the formal repository on 2026-07-27. The supplied SHA-256
`493519679a8b36598ac502d50eb8a020842d8463fb716b5260a1804fdf49bf57` matched the local archive.
An independent ZIP audit found 180 files, one bounded root prefix, no traversal, and no `.git`,
`.codegraph`, `build`, or `node_modules`; every archived byte matched the supplied extracted source
tree.

Fresh Windows acceptance used CMake 4.2.0, Ninja 1.11.1, Python 3.12.10, and MSVC 19.43.34810.0:

- `cmake -S . -B build/owner-msvc-release -G Ninja -DBUILD_TESTING=ON
  -DCMAKE_BUILD_TYPE=Release` passed;
- `cmake --build build/owner-msvc-release --parallel 2` passed with 74 Ninja steps;
- the focused `unit_plugin_package_checker` test passed;
- full CTest passed 33/33 in 21.07 seconds; and
- `cmake --build build/owner-msvc-release --target check-exports` passed with 20 SDK symbols and one
  Mock plugin symbol.

The previously network-blocked optional MCP regression also completed with Node.js 22.23.1 and npm
10.9.8. `npm ci --ignore-scripts`, typecheck, lint, all 43 Node tests, and Prettier checking passed.
The unchanged lockfile currently reports four advisories: two moderate and two high. Three affect
the production dependency graph (`@hono/node-server`, `@modelcontextprotocol/sdk`, and `fast-uri`);
the fourth is the development dependency `brace-expansion`. No automatic audit fix or dependency
change was made because dependency upgrades require a separate reviewed ADR and compatibility
assessment.

Diff and security review found that the supplied checker accepted an NTFS alternate-data-stream
manifest path. Formal synchronization therefore adds a fail-closed Windows path-syntax check before
file access. It rejects UNC and device namespaces, alternate data streams, reserved device names,
drive-relative paths, and components with trailing dots or spaces. Direct negative tests cover
manifest and binary paths, and the focused suite passed after the correction. This does not change
the runtime, ABI, plugin ABI, exports, or dependency graph.

The supplied directory contains no Git metadata, and the owner-reported local checkpoint
`180cc96` is not present in the formal repository object database. That identifier cannot be
cryptographically verified or preserved as the formal commit. The verified ZIP digest and exact
14-file M2.0 delta are the accepted import evidence; the formal repository creates a new commit on a
dedicated stacked branch. The original ZIP remains unchanged.

### Formal remote delivery evidence

Formal synchronization used the stacked branch `agent/m2-plugin-package-readiness` and Draft PR
[#2](https://github.com/barning2grace-hash/aibc-product/pull/2), targeting
`feat/m1-image-foundations`. No commit was pushed to `main`.

The remote implementation history is:

- `bcc6716cd80c16542e7444bf7a82722f731ad683` — the reviewed 14-file M2.0 import plus Windows
  package-path hardening;
- `8d532be31812051b935ee96bc2a294b10eae095d` — canonicalize generated CLI fixtures for the
  GitHub Windows runner's short-path representation.

The same fixture correction was applied to the stacked M1 base at
`c50a5d0f1a6b99370ff14acd7a3363ca18fa334b`. On those exact source revisions, ordinary push and PR
CI passed:

- M1 native push run `30260801759` and PR run `30260804654`;
- M1 policy/MCP push run `30260801730` and PR run `30260804730`;
- M2 native push run `30260804316` and PR run `30260807177`; and
- M2 policy/MCP push run `30260804370` and PR run `30260807164`.

Both native run pairs passed Windows MSVC Debug/Release, Linux GCC/Clang Debug/Release, GCC and Clang
ASan+UBSan, and the Clang fuzz corpus. The first intermediate M1 push run `30260424483` remains
failed evidence: it showed that canonicalizing the executable/plugin paths was insufficient because
the generated fixture still used the runner's `RUNNER~1` alias. That run was not rerun or presented
as success.

PR #1 and PR #2 remain Draft. Independent approval, protected-main integration, the M1.13 manual
promotion run, tags, releases, and publication remain intentionally unperformed.
