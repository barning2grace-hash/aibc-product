# M1.6 Image Foundations Closeout Audit Execution Plan

## Goal

Close the M1 image-foundations engineering milestone by auditing the complete change set from the
M0 checkpoint `19cb05625059d25d66cedc210f8b789cb27e4bdc` through the M1.5 implementation
checkpoint `844c0e3`, independently reviewing the four highest-risk boundaries, and rerunning every
locally available build, compatibility, sanitizer, protocol, schema, export, policy, and diff gate.

This is a closeout and evidence task. It must not add a product feature or capability. A narrowly
scoped security or test correction is permitted only when it resolves a concrete audit finding,
does not change a public contract, and is fully revalidated. The parent M1 final milestone may be
checked only if every required local gate passes and all independent review findings are resolved
or recorded as an explicit blocker.

## Non-goals

- No barcode detection, localization, binarization, sampling, parsing, checksum, ECC, decoding, or
  other algorithm.
- No public/plugin ABI extension, product or protocol version bump, new export, dependency,
  fixture format, image-file decoder, network access, source authority, tool, transport, or plugin.
- No release preparation that mutates version metadata, packaging, signing, SBOM, tag, branch,
  remote, or published artifact.
- No cleanup, refactor, reformat, or test weakening unrelated to an audit finding.
- No claim that Linux Clang or remote GitHub Actions ran locally.

## Inputs and authority

- Requirement IDs: `M1-001` through `M1-008` in
  `docs/plans/20260716-m1-image-foundations.md`.
- Compatibility anchors: M0 checkpoint `19cb056`, M0 ABI checkpoint `883a1cd`, M1.2 checkpoint
  `253b89c`, M1.3a checkpoint `df45007`, M1.3b checkpoint `c65f487`, M1.4 checkpoint `f729a8b`,
  and M1.5 checkpoint `844c0e3`.
- Frozen contracts: `docs/M1_IMAGE_FOUNDATIONS_CONTRACT.md`, focused M1.3b/M1.4/M1.5 plans,
  `docs/ABI_AND_PLUGIN.md`, `docs/MCP_CONTRACT.md`, `docs/SECURITY.md`, and
  `docs/QUALITY_GATES.md`.
- Existing tests: native unit/integration/negative/ABI/fuzz-smoke suites, frozen M0 clients/Host/
  plugin directions, CLI/Worker schemas, MCP fake-Worker integration, sanitizer configurations,
  and binary export audits.
- CI authority: checked-in GitHub Actions only; no remote run is authorized by this task.

## Constraints

- Clean-room restrictions and prohibited upstream identifiers remain unchanged.
- `AIBC_ABI_VERSION` remains `0x00010000`; `AIBC_V1_SCAN_OPTIONS_MIN_SIZE` remains 16; the plugin
  table and sole plugin export remain unchanged.
- M0 public headers remain byte-exact copies of checkpoint `19cb056` and every M0/current
  compatibility direction remains executable.
- Machine stdout remains protocol-only. Trace and decoded payload remain untrusted structured data
  and never enter compact MCP text or operational logs.
- Native production dependencies remain the standard library and OS loader APIs only. MCP package
  and lockfile dependencies remain exactly pinned and unchanged.
- `.codegraph/`, build outputs, `node_modules`, `dist`, temporary reports, and local machine state
  must not enter the checkpoint.

## Audit design

### 1. Independent review tracks

Run four bounded, read-only reviews over the actual `19cb056..844c0e3` change set and current
source. Each reviewer must report findings by severity with file/line evidence, or explicitly state
that no actionable finding was found:

1. C ABI and compatibility: layouts, `struct_size`, ownership, status values, calling convention,
   M0 clients/Host/plugin compatibility, trace lifetime, and export controls.
2. CMake and CI: target language levels, build matrices, sanitizer/fuzz execution, pinned Actions,
   permissions, timeouts, artifact paths, Windows/ELF audits, and policy coverage.
3. Worker and MCP: revisioned schemas, mapping, response validation, root/path security, subprocess
   isolation, line/deadline bounds, stdout purity, trace/payload trust, and 1.0 compatibility.
4. Security and negative tests: checked arithmetic, image/ROI/workspace bounds, malicious plugins,
   malformed protocol recovery, secret/identifier policy, and whether tests can falsely pass.

The primary agent integrates evidence, resolves only in-scope findings, and reviews the final diff.

### 2. Full local verification

Perform clean rebuilds and complete CTest runs for MSVC Debug/Release, MinGW Debug/Release, WSL GCC
Release, and WSL GCC ASan+UBSan. Repeat the plugin-conformance integration test 100 times in at
least one Windows and one sanitized Linux configuration. Re-run the Node 22 MCP typecheck, lint,
build, complete test suite, and formatting gate.

Explicitly rerun MSVC, MinGW, and ELF SDK/Mock export audits; Draft 2020-12 meta-validation; Ajv 2020
strict compilation; M0 header blob comparison; repository policy; dependency/lockfile no-change;
schema 1.0 no-change; `git diff --check`; and the complete M1 diff review.

### 3. CI and release-readiness audit

Statically inspect every workflow for exact Ubuntu GCC/Clang, Windows MSVC, sanitizer, Node/schema,
format/policy, export, and timeout coverage. Confirm Actions are pinned to full commit SHAs,
`permissions: contents: read`, credential persistence is disabled where checkout is used, and no
publish/deploy/tag step exists.

The audit may conclude that M1 engineering is locally complete while release remains blocked. A
0.2.0 version bump, tag, signing, SBOM generation, packaging, remote CI result, and public release
are separate explicitly authorized work.

## File-level plan

- `docs/plans/20260717-m1-6-closeout-audit.md` and the parent M1 plan: record the frozen audit
  scope, commands, findings, results, deviations, and remaining release gates.
- `src/common/fixture.cpp`, `src/common/fixture.hpp`, `apps/aibc-worker/main.cpp`,
  `services/aibc-mcp/src/index.ts`, and `services/aibc-mcp/src/worker-manager.ts`: close the reviewed
  path-root TOCTOU, intermediate-link, ordinary root-replacement, and duplicate-JSON-key fail-closed
  gaps without changing public interfaces or schemas.
- `.github/workflows/native.yml`, the top-level/test CMake files, and the existing image fuzzer:
  ensure the M1 fuzzer runs under ASan+UBSan with warnings as errors and can reach bounded valid as
  well as malformed layouts.
- Existing ABI, image, plugin, Worker, MCP, policy, and fake-plugin/fake-Worker tests: strengthen
  frozen-tail, full-layout/calling-convention, exact/one-over limit, lifecycle-order, path-root,
  correlation, shutdown, duplicate-key, and secret-policy coverage.
- Public headers, plugin ABI, schemas, exports, versions, dependencies, and fixtures remain
  unchanged. Every non-document correction above is tied to an independent review finding and is
  included only after the complete validation matrix passes.

## Tests and evidence

- Six clean native builds and six complete CTest suites.
- M0 C client to current SDK, M0 C++17 client to current SDK, current Host to M0 plugin, and M0 Host
  to current plugin on every supported local profile.
- ASan+UBSan with leak detection and halt-on-error; existing fixed fuzz smoke corpus.
- Plugin lifecycle, thread-model, ownership, malformed sink, ROI/orientation, workspace, trace, CLI
  schema, Worker 1.0/1.1, recovery, EOF, and broken-pipe tests.
- MCP tools/list, strict input/output, malformed Worker, root revocation, subprocess environment,
  deadline, size, revision, and untrusted payload/trace tests.
- Exact SDK/Mock exports on PE and ELF, ABI manifests, all 16 JSON schemas, strict Ajv production
  schemas, policy, legacy-file hashes, dependency lock, workflow pinning, and complete Git diff.

## Risks and mitigations

- Cached mixed-layout objects could hide ABI failures. Use clean-first builds before final CTest.
- A green local matrix could be mistaken for remote GCC/Clang CI proof. Record local toolchains and
  keep remote CI explicitly unexecuted.
- Review duplication could be mistaken for independence. Keep the four review tracks bounded and
  preserve their separate finding reports before primary-agent integration.
- Closeout could drift into release or M2 algorithm work. Stop at documented engineering readiness;
  do not change versions, tags, packages, remotes, or algorithms.
- Rollback is a normal revert of the single closeout checkpoint. `844c0e3` remains the reviewed
  M1.5 implementation recovery point.

## Milestones

- [x] Freeze M1.6 closeout scope, authorities, review tracks, and completion criteria.
- [x] Complete and integrate the four independent review tracks.
- [x] Complete six clean native build/test matrices and sanitizer/plugin stress gates.
- [x] Complete MCP, schema, export, policy, compatibility, CI, and full-diff audits.
- [x] Record focused and parent Outcomes with exact evidence and remaining release blockers.
- [x] Create one local closeout checkpoint; do not push, tag, publish, or release.

## Outcome

### Independent findings and corrections

All four read-only review tracks completed and the primary-agent review confirmed each finding
against current source before editing:

- C ABI/compatibility found no ABI drift, but the frozen M0 C and C++ clients passed null scan
  options and therefore did not exercise the 16-byte M0 tail boundary. They now pass the exact M0
  structure. The current-header probe now checks every M0 plus M1 constant, layout, offset,
  platform data-model fact, and exact `AIBC_CALL` function type. A final review also found and
  closed a manifest-merge weakness by comparing the M0 `ScanOptions` alignment and every frozen
  prefix offset before the M1 tail layout can replace the expected whole structure. Platform facts
  remain split across MSVC, MinGW, and Linux manifests.
- CMake/CI found that the coverage-guided job omitted `fuzz_image_foundations`, did not explicitly
  enable the project ASan/UBSan configuration, and did not apply warnings-as-errors to fuzz targets.
  Those gates are now explicit; the image fuzzer also reaches small valid layouts and malformed
  plane combinations instead of being dominated by huge invalid dimensions.
- Worker/MCP found that an intermediate link beneath an allowed root was accepted and that
  `JSON.parse` silently accepted duplicate response keys. Both native Worker and MCP now reject
  lexical-to-final path changes, and WorkerManager performs bounded structural duplicate-key
  rejection at every object nesting level before parsing and schema validation.
- Security/negative review found a root-swap TOCTOU because native file loading re-canonicalized a
  mutable allow-root at request time. A final review then showed that a canonical path string alone
  still allowed ordinary-directory replacement. The Worker now freezes the actual root object:
  Windows retains a root handle that disallows delete sharing, while POSIX retains a directory fd,
  verifies device/inode identity, and opens every relative component with `openat`/`O_NOFOLLOW`.
  Tests additionally cover ordinary and linked root replacement, inside-root directory links,
  request-ID correlation, shutdown stdout purity, image arithmetic/layout boundaries, invalid
  plugin thread models, exact and one-over sink limits, exact lifecycle order, and common
  prefixed/unquoted/YAML/CMake secret assignments plus hidden env and private-key files.

The path changes are a security hardening deviation from the initial documentation-only
expectation: file inputs traversing any symlink, junction, or reparse point are now deterministically
rejected, and an allow-root cannot silently change identity after startup. This matches the frozen
fail-closed source-authority contract. No public C/C++ or plugin ABI, symbol export,
protocol/schema, dependency, version, fixture, image-decoder, network, or barcode-algorithm
behavior changed.

### Commands and results

The final clean build and CTest matrix used these commands (the four Windows commands ran from a
Visual Studio x64 developer environment where applicable):

```text
cmake --build build/msvc-debug --config Debug --clean-first --parallel
cmake --build build/msvc-release --config Release --clean-first --parallel
cmake --build build/mingw-debug --clean-first --parallel
cmake --build build/mingw-release --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-release --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-sanitized --clean-first --parallel
ctest --test-dir build/msvc-debug -C Debug --output-on-failure --timeout 120
ctest --test-dir build/msvc-release -C Release --output-on-failure --timeout 120
ctest --test-dir build/mingw-debug --output-on-failure --timeout 120
ctest --test-dir build/mingw-release --output-on-failure --timeout 120
PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ctest --test-dir build/wsl-gcc-release --output-on-failure --timeout 120
PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --test-dir build/wsl-gcc-sanitized --output-on-failure --timeout 120
```

All six builds passed and all six suites passed 25/25, for 150/150 final tests. The suites execute
the M0 C11 and C++17 clients against the current SDK, current Host against the M0 plugin, M0 Host
against the current plugin, both ABI manifests, input/ownership tests, plugin lifecycle and
conformance, CLI schemas, Worker 1.0/1.1 negative and recovery tests, fuzz smoke, policy, and export
audits. ASan+UBSan and leak detection reported no finding. The first WSL CTest attempt used the
system `jsonschema` and failed only the two schema tests because that old package lacked
`Draft202012Validator`; rerunning with the repository-local absolute `PYTHONPATH` above passed
25/25. A raw MSVC shell likewise lacked the SDK include environment; the final clean builds used
`vcvars64.bat` and passed. One incremental MSVC link briefly reused a stale CLI object after an
internal fixture signature change; the required clean-first build rebuilt all 74 targets and
passed, so no mixed-layout object was accepted as final evidence.

Plugin stress used:

```text
ctest --test-dir build/msvc-debug -C Debug -R ^integration_plugin_conformance$ --repeat until-fail:100 --output-on-failure
PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1:halt_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --test-dir build/wsl-gcc-sanitized -R ^integration_plugin_conformance$ --repeat until-fail:100 --output-on-failure
```

Both completed 100/100 with no sanitizer finding. The final MCP gate used Node 22.23.1 and ran
`npm run typecheck`, `npm run lint`, `npm test`, and `npm run format:check`; all passed and the
complete Node test suite passed 43/43. Draft 2020-12 meta-validation passed all 16 checked-in
schemas, and strict Ajv 2020 compilation passed all eight production schemas.

Explicit `tools/check_exports.py` audits passed for MSVC, MinGW, and ELF: each SDK binary exposes
exactly the 20 allowlisted symbols and each Mock plugin only `aibc_plugin_query`. The four M0 header
blob IDs remain `c8909730`, `99e26660`, `a5a1776`, and `c8b996c8`; dependency/package-lock files
and all nine schema 1.0 files are unchanged from M0. Repository policy, the dedicated secret-policy
matcher, workflow pin/permission/credential/no-release inspection, Visual Studio-bundled
clang-format 19 dry-run on all closeout C/C++ changes, `git diff --check`, and the full
`19cb056..HEAD` plus closeout diff review passed. `.codegraph/` remains local and untracked.

After all corrections, the same four bounded reviewers rechecked the final diff for C ABI,
CMake/CI, MCP/Worker, and security/negative-test regressions. All final reviews reported no
actionable finding.

### Remaining limits and release boundary

Linux Clang, local `clang-format-18`, and remote GitHub Actions were not available or authorized in
this local run. The checked-in Ubuntu GCC/Clang, Windows MSVC, sanitizer/fuzz, and Node/policy jobs
remain the execution authority for those environments; all Actions references are full commit SHAs,
checkout credential persistence is disabled, permissions are read-only, and no publish/deploy/tag
step exists. A version bump, release tag, packaging, signing, SBOM, remote push, publication, and
real barcode or image-file decoding remain separate explicitly authorized work and were not done.
