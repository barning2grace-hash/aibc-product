# M1 Image Foundations Execution Plan

## Goal

Deliver an additive, ABI-compatible M1 image-foundation slice that makes region-of-interest,
orientation, bounded per-decode workspace, and privacy-safe basic trace behavior explicit and
testable across the native C ABI, C++ wrapper, CLI, JSONL Worker, and MCP adapter.

M1 must remain algorithm-free. A valid request, including a valid ROI or non-zero orientation,
continues to produce a successful `NO_SYMBOL` result from the owned Mock plugin.

### Requirement IDs

- `M1-001`: Preserve binary and source compatibility with the committed M0 C ABI.
- `M1-002`: Define and validate a bounded ROI in stored-image coordinates.
- `M1-003`: Accept only orientation values 0, 90, 180, and 270 and define their coordinate
  semantics.
- `M1-004`: Normalize a Gray8 ROI to a zero-copy plugin view with checked pointer/stride arithmetic.
- `M1-005`: Add a bounded call-local workspace without exposing a new public allocator contract.
- `M1-006`: Add bounded, result-owned, payload-free `none|basic` trace events.
- `M1-007`: Carry the new options through CLI, Worker, and MCP without bypassing the public C ABI.
- `M1-008`: Expand ABI, boundary, fuzz, schema, and integration gates without weakening M0 tests.

## Non-goals

- No barcode detection, localization, sampling, binarization, parsing, checksum, ECC, fusion, or
  decoding logic.
- No geometry result, validation result, candidate, `SoftEdge`, or `SoftModule` implementation.
- No PNG, JPEG, WebP, camera, video/session, GUI, or image conversion dependency.
- No additional native production dependency, network access, automatic plugin discovery, or
  remote MCP transport.
- No new public Workspace handle or caller-supplied allocator in M1.
- No in-flight termination of an in-process plugin, production plugin signing, or process pool.
- No new pixel format beyond Gray8 and no multi-plane YUV/RGB support. M1 strengthens the plane
  contract but does not claim unsupported formats.

## Inputs and authority

- Requirement IDs: `M1-001` through `M1-008` above.
- Standards clauses: C11 public ABI, C++17 wrapper, C++20 internals, JSON Schema Draft 2020-12,
  MCP revision 2025-11-25.
- Architecture documents: `docs/ARCHITECTURE.md` sections 2-4, `docs/ABI_AND_PLUGIN.md` sections
  1-4 and 8, `docs/SECURITY.md`, and `docs/QUALITY_GATES.md`.
- Existing contracts: `docs/M0_CONTRACTS.md`, the checked-in M0 export allowlists, and Worker JSONL
  v1.0.
- Existing tests: native ABI/ownership/input/plugin suites, CLI Schema tests, Worker negative tests,
  MCP fake-worker integration tests, sanitizer jobs, and export audits.
- Approved SDK/API documents: the committed M0 public headers at commit `19cb056`.

## Constraints

- Clean-room: use only AIBC-owned code and fixtures. Do not access or copy prohibited barcode
  projects, identifiers, tables, structures, or tests.
- ABI: keep the `aibc_v1_` prefix and ABI version 1. Existing status values, field offsets,
  minimum-size constants, calling convention, ownership, and 18 M0 exports must not change.
- Compatibility: new structure fields are appended only. The implementation reads an appended
  field only when the caller-provided `struct_size` contains the complete field. Unknown trailing
  bytes are ignored.
- Security: use checked add/multiply/offset arithmetic before every ROI or plane calculation. Trace
  data must not contain pixels, payload bytes/text, paths, plugin raw diagnostics, secrets, or
  caller-provided strings.
- Performance: validation and ROI normalization are O(plane count), perform no pixel scan or copy,
  and keep the `trace=none` path free of clock reads and trace-event allocation.
- Threading: do not introduce shared mutable scratch state in Runtime or Scanner. Concurrent decode
  calls use independent call-local workspaces and continue to obey plugin thread models.
- Portability: Linux GCC/Clang and Windows MSVC remain primary. Use fixed-width public fields and no
  platform types across ABI boundaries.
- Dependencies: native production targets remain dependency-free beyond the standard library and
  OS loader APIs. TypeScript dependencies remain exactly pinned unless separately approved.
- Protocol purity: stdout remains JSON/JSONL/MCP frames only; all operational logs remain bounded
  stderr codes.

## Proposed design

### 1. Additive C ABI

Add public constants and structures without changing existing prefixes:

- `aibc_v1_orientation` constants for 0, 90, 180, and 270 degrees. The existing
  `orientation_degrees` field remains in place and retains its `uint32_t` representation.
- `aibc_v1_region` containing `struct_size`, `x`, `y`, `width`, `height`, and `flags`.
- Append `trace_level`, a zero-required reserved field, and `region` to
  `aibc_v1_scan_options`. The existing `AIBC_V1_SCAN_OPTIONS_MIN_SIZE` remains frozen at the M0
  prefix ending in `timeout_ms`.
- `aibc_v1_trace_level` with `AIBC_TRACE_NONE` and `AIBC_TRACE_BASIC` only.
- `aibc_v1_trace_event_view` containing `struct_size`, numeric stage, stable status, flags, and
  `duration_ns`. It contains no pointer fields.
- Add `aibc_v1_result_set_get_trace_count` and `aibc_v1_result_set_get_trace_event`. Returned trace
  views are borrowed until ResultSet release, matching result/diagnostic ownership.

This increases the SDK export allowlist from 18 to exactly 20 symbols. The plugin export remains
exactly `aibc_plugin_query`, and the plugin function table is not extended in M1.

The product version becomes 0.2.0 only after all M1 gates pass; `AIBC_ABI_VERSION` remains 1.

### 2. Plane, ROI, and orientation semantics

- `ImageView.width` and `height` describe the stored Gray8 plane before orientation.
- Row stride may include padding. The accessible span remains
  `(height - 1) * row_stride + width`, checked against `data_size` and the 64 MiB limit.
- An absent region is represented by an M0-sized ScanOptions or `region.struct_size == 0`; it means
  the full stored image.
- A present region uses half-open stored-image coordinates `[x, x + width) × [y, y + height)`.
  Width and height must be non-zero, flags must be zero, addition must not overflow, and the region
  must be wholly inside the image.
- Orientation is a clockwise rotation needed to present stored coordinates as upright. M1 records
  and routes this metadata but performs no pixel rotation. Future geometry remains outside M1.
- ROI is applied in stored coordinates before orientation. The host creates a zero-copy normalized
  plugin view by advancing the Gray8 pointer with checked `y * stride + x`, preserving row stride,
  narrowing width/height, and reducing the accessible `data_size` without reading pixels.
- Existing M0 plugins receive normalized ROI views for orientation 0. A capability flag declares
  support for non-zero orientation metadata; plugins without it are skipped for those requests.
  Skipping all plugins remains a valid `NO_SYMBOL` outcome, not an unsupported image-format error.
- The Mock plugin declares orientation-metadata support and still returns `NO_SYMBOL` without
  examining pixels.

### 3. Bounded call-local workspace

Introduce an internal `BoundedWorkspace`/`DecodeContext`:

- one workspace per synchronous decode call, never shared across threads;
- a checked bump allocator with explicit alignment, mark/rewind, and reset;
- a fixed M1 cap of 1 MiB per call and deterministic `LIMIT_EXCEEDED` on exhaustion;
- used for the normalized plane/view, compatible-plugin dispatch list, and temporary trace builder;
- all data that survives decode is copied into ResultSet-owned storage before the workspace dies.

No Workspace type, STL allocator, or memory-resource pointer crosses the public or plugin ABI.

### 4. Basic trace

`trace=none` preserves M0 behavior. `trace=basic` records a maximum of 64 numeric events covering:

- input validation;
- region normalization;
- plugin routing;
- each bounded plugin decode attempt;
- final status.

Events are ordered by execution, copied into ResultSet, and accessible after Runtime/Scanner/plugin
release. Durations use a monotonic clock and are informational; tests assert bounds and event order,
not exact timing. A plugin cannot inject trace fields. Trace overflow becomes a bounded diagnostic
and never an unbounded response.

### 5. CLI, Worker, and MCP propagation

- CLI decode adds `--roi <x,y,width,height>`, `--orientation <0|90|180|270>`, and
  `--trace <none|basic>`. Defaults preserve full-image, orientation 0, trace none.
- Capabilities and decode JSON advance to schema version 1.1 and advertise ROI, orientation, and
  basic-trace support. `self-test` remains schema 1.0 unless its shape changes.
- Worker JSONL adds protocol 1.1 with flat optional scalars:
  `roi_x`, `roi_y`, `roi_width`, `roi_height`, `orientation_degrees`, and `trace`.
- The M1 Worker continues accepting protocol 1.0 and returns the unchanged 1.0 response shape for
  legacy requests. Protocol 1.1 responses use the 1.1 decode schema. Mixed/partial ROI fields are
  rejected.
- MCP `barcode.decode` adds an optional strict `region` object, optional orientation, and
  `trace: none|basic`. The adapter validates before spawning/sending, flattens the request for
  Worker 1.1, and validates the 1.1 result after receipt.
- MCP continues to support only allow-root-intersected local Gray8 `file_uri`; no source expansion,
  shell, network, base64, resource, or artifact retrieval is added.
- `structuredContent` remains authoritative. Compact text still contains only status, request ID,
  and symbol count; trace details are never repeated into text or logs.

### 6. Ownership, failure, and compatibility behavior

- Pixels, Region, ScanOptions, and normalized views are borrowed only for synchronous decode.
- Trace events are copied and owned by ResultSet. `NO_SYMBOL` returns a non-null ResultSet that may
  contain requested trace events.
- Invalid orientation, malformed/partial ROI, non-zero reserved values, and invalid extension sizes
  return `INVALID_ARGUMENT`; overflow or configured hard limits return `LIMIT_EXCEEDED`.
- Output handles are nulled before validation. Existing null-release and TLS last-error behavior is
  unchanged.
- M0 callers compiled against the frozen M0 header continue to link and run against M1. An M0 plugin
  compiled against the frozen plugin header continues to load and decode orientation-0 requests.
- M1 remains a synchronous API. Non-zero native `timeout_ms` and in-flight cancellation remain
  deferred rather than simulated.

## File-level plan

### Completed M1.1 scope: frozen M0 compatibility baseline

This implementation slice is limited to `M1-001` and the first milestone. It does not implement
ROI, orientation, strengthened Gray8 span behavior, workspace, trace, Worker/MCP 1.1, image-file
decoding, or barcode algorithms. Production sources and current public headers remain unchanged.

- `tests/abi/baselines/m0/include/aibc/{aibc.h,aibc.hpp,aibc_plugin.h,aibc_version.h}`:
  extract the four owned public headers byte-for-byte from commit
  `19cb05625059d25d66cedc210f8b789cb27e4bdc`; never reformat or modernize them.
- `tests/abi/m0_c_client.c`: compile as C11 against only the frozen headers, link the current SDK,
  load the current Mock plugin, decode Gray8 to `NO_SYMBOL`, and release every handle.
- `tests/abi/m0_cpp_client.cpp`: compile as C++17 against only the frozen wrapper/header, assert
  its no-throw move-only ownership contract, and run it against the current SDK and Mock plugin.
- `tests/abi/m0_plugin.cpp`: build a deterministic no-symbol plugin solely against the frozen M0
  plugin header and expose only `aibc_plugin_query`.
- `tests/abi/current_host_m0_plugin.cpp`: use the current public SDK/Host path to validate M0 plugin
  negotiation, capabilities, create/configure/self-test/decode/destroy lifecycle, and no-symbol
  ownership.
- `tests/abi/m0_host_current_plugin.cpp`: build a C++17 M0 Host against only the frozen plugin
  header, load the current Mock plugin, copy no more than its known M0 table prefix, and ignore any
  appended tail.
- `tests/abi/m0_abi_probe.cpp`, `tests/abi/m0_abi_manifest.json`, and
  `tests/abi/test_m0_abi_manifest.py`: freeze header hashes, 18 SDK exports, the single plugin
  export, constants, calling convention, and per-toolchain structure sizes/alignments/offsets.
  MSVC, MinGW, and Linux facts remain separate profiles even when individual values coincide.
- `tests/CMakeLists.txt`: add test-only targets and CTest registrations; no production target,
  dependency, export control, or install surface changes.
- This plan: record progress, exact validation commands/results, deviations, and remaining risks.

### CodeGraph pre-change audit

- Tool: CodeGraph `1.4.1`.
- Command: `codegraph index .`, run with working directory
  `D:\work\aibc_codex_bootstrap\product`.
- Indexed commit: `4df9d53af2b9b8c1c8220597a61a6983fb194389`.
- Include scope: `.` resolving only to the aibc-product Git root; 41 code files were indexed.
- Excluded by repository ignore/local index rules: `.git/**`, `.codegraph/**`, `build/**`,
  `services/aibc-mcp/node_modules/**`, and `services/aibc-mcp/dist/**`. Parent and sibling paths,
  including `../reference-lab/**`, are structurally outside the indexed root and were not read.
- Pre-change graph database SHA-256:
  `b8eb364946a1c46b324139c1c72a82a5a0df48b65dcc6627bdac1fdd6130607a`.
- Status after refresh: 627 nodes, 1,498 edges, up to date. `.codegraph/` remains local and must not
  be staged or committed.

### Active M1.2 contract gate

This contract-only slice freezes `M1-002` through `M1-005` before production changes:

- `docs/M1_IMAGE_FOUNDATIONS_CONTRACT.md`: define exact future ABI field order and offsets,
  nested `struct_size` rules, stored Gray8 span, zero-copy ROI normalization, orientation routing,
  bounded call-local workspace behavior, status mapping, and required tests.
- The next implementation slice is deliberately narrower: internal checked arithmetic,
  NormalizedImage/ROI normalization, BoundedWorkspace, and direct unit/fuzz-smoke tests only.
- The next slice must not yet change public headers, exports, plugin capabilities or dispatch, Mock,
  CLI, Worker, MCP, schemas, fixture format, product version, or dependencies.
- The second implementation milestone remains unchecked until those internal components and tests
  pass; completing this design gate is not an implementation claim.

CodeGraph was refreshed at checkpoint `883a1cd4d292fb55032167d28ea20b24db30607a` with
`codegraph index .`: 52 files, 825 nodes, and 1,770 edges. The refreshed database SHA-256 is
`835c684bc568d26f01db39ac4d5a763fc7ce5cbad6f0f0fc3b8e0350b2a6816f`. The local `.codegraph/`
directory remains excluded from review and commit scope.

### Full M1 implementation map

- `include/aibc/aibc.h`: append Region/trace types and ScanOptions fields; add two trace accessors
  while preserving every M0 offset and minimum-size constant.
- `include/aibc/aibc.hpp`: add value helpers for region/orientation/trace and borrowed trace access
  without exceptions or ownership ambiguity.
- `src/core/image_view.*`: move checked plane/ROI/orientation validation and zero-copy normalization
  out of the generic core file.
- `src/core/workspace.*`: implement the internal bounded call-local bump workspace.
- `src/core/internal.hpp`, `src/c_api/aibc.cpp`: add DecodeContext/TraceData storage, option parsing,
  ResultSet ownership, and the two exported accessors.
- `src/plugin_host/plugin_host.*`, `include/aibc/aibc_plugin.h`: add the orientation capability flag,
  route compatible plugins, and preserve the v1 plugin table.
- `plugins/mock/mock_plugin.cpp`: declare orientation metadata support while retaining deterministic
  no-symbol behavior.
- `apps/aibc-cli/main.cpp`, `apps/aibc-worker/main.cpp`, `src/common/responses.*`: parse, validate,
  propagate, and serialize M1 options with protocol-pure stdout.
- `schemas/native/*`, `schemas/mcp/*`: add strict 1.1 capability/decode/Worker definitions while
  retaining legacy Worker 1.0 validation.
- `services/aibc-mcp/src/index.ts`, `worker-manager.ts`, and MCP tests: validate the new tool input,
  send Worker 1.1, and reject malformed/oversized/mismatched trace responses.
- `exports/aibc.allow`, `exports/aibc.def`, `exports/aibc.map`: add exactly the two trace functions;
  keep the three files synchronized.
- `tests/abi/baselines/m0/include/aibc/*`: check in the owned M0 public/plugin header snapshot solely
  for compatibility builds.
- `tests/abi/*`, `tests/unit/*`, `tests/integration/*`, `tests/negative/*`: add ABI layout,
  M0-client/M0-plugin compatibility, ROI/orientation, workspace, ownership, protocol, and trace
  tests.
- `fuzz/fuzz_gray8_fixture.cpp`, new option/region fuzz target, and corpora: cover extension sizes,
  region arithmetic, orientations, and trace selection.
- `CMakeLists.txt`, `tests/CMakeLists.txt`, CI workflows, `docs/M0_CONTRACTS.md`,
  `docs/M1_IMAGE_FOUNDATIONS_CONTRACT.md`, README, and dependency notices: wire targets and
  document the additive contract.

## Tests and evidence

### ABI and compatibility

- C11 and C++ compile tests assert all M0 field offsets/minimum sizes and stable status values.
- Build an M0-header client and M0-header plugin from the checked-in snapshot, link/load them against
  the M1 library, and run decode/ownership/lifecycle checks.
- Verify an M0-sized ScanOptions defaults to full image, orientation from ImageView, and trace none.
- Test every boundary at which an appended field becomes fully readable; incomplete appended fields
  must not be dereferenced.
- Audit 20 exact SDK exports and one exact plugin export on PE/MinGW/ELF.

### ROI, orientation, and plane boundaries

- Full image, one-pixel ROI, edge-touching ROI, padded stride, minimum data span, and maximum legal
  dimensions.
- Reject zero-sized present ROI, x/y at or past the edge, `x + width` and `y + height` overflow,
  stride multiplication overflow, data one byte short, non-zero flags/reserved fields, unknown
  orientation, and unknown trace level.
- Verify normalized pointer offset, width/height, stride, reduced data span, no pixel copy, and no
  out-of-range read using a purpose-built conformance plugin.
- Test all four orientations, orientation plus ROI, unsupported plugin capability routing, and
  deterministic no-symbol behavior.

### Workspace, ownership, and threading

- Alignment, exact-capacity allocation, one-byte overflow, mark/rewind, reset, and checked-size
  tests for BoundedWorkspace.
- Trace and ResultSet remain valid after Runtime, Scanner, plugin instance, and workspace teardown.
- Concurrent decode calls use independent workspace/trace state under reentrant, instance-serial,
  and global-serial plugins; ThreadSanitizer remains a later optional gate if locally available.
- `trace=none` produces zero events and performs no monotonic clock reads through an injected test
  clock/counter.

### CLI, Worker, and MCP

- Byte/schema tests for CLI defaults and every new option; invalid syntax and partial ROI retain
  stdout purity and documented exit codes.
- Worker protocol 1.0 regression tests plus 1.1 valid, duplicate, unknown, partial, overflow,
  malformed, 64 KiB boundary, recovery, shutdown, EOF, and broken-pipe cases.
- MCP tools/list exactness, pre-spawn input rejection, file-root enforcement, ROI/orientation
  mapping, no-symbol trace, invalid Worker trace, wrong revision/ID, crash, timeout, oversize, and
  prompt-injection-as-untrusted-data tests.
- JSON Schema validation before and after every MCP Worker call; no coercion, defaults, remote refs,
  or extra-field removal.

### Fuzz, sanitizer, policy, and performance

- Fuzz Gray8 header plus ScanOptions/Region extension bytes and a fixed Worker 1.0/1.1 corpus under
  Clang ASan+UBSan.
- Run Linux GCC/Clang Debug/Release, Windows MSVC Debug/Release, GCC/Clang ASan+UBSan, format/policy,
  Node 22 MCP/schema, and export jobs.
- Local validation repeats the M0 six-matrix procedure where toolchains exist, audits Release
  artifacts for checkout paths/timestamps, and reviews the full diff.
- Add a zero-copy assertion/instrumented test: ROI normalization must not inspect or copy pixel
  contents. Basic trace remains capped at 64 events and within the existing response-size budget.

## Risks and mitigations

- Appending ScanOptions fields can be read accidentally from M0 callers. Mitigation: one
  `field_present(struct_size, offsetof, sizeof)` helper, frozen-header tests, and sanitizer coverage.
- ROI plus orientation can create ambiguous coordinates. Mitigation: define ROI strictly in stored
  pre-orientation coordinates and defer output geometry until a separate reviewed contract exists.
- A shared workspace would silently reduce Scanner concurrency. Mitigation: use one workspace per
  decode call and stress all plugin thread models.
- Trace can leak data or destabilize deterministic output. Mitigation: numeric host-generated events
  only, no caller/plugin strings or hashes, trace disabled by default, strict event/response caps.
- Protocol 1.1 could break a legacy Worker client. Mitigation: the new Worker accepts 1.0 unchanged,
  revision-specific schemas are checked in, and MCP negotiates only the bundled 1.1 Worker.
- New exports can drift between PE and ELF controls. Mitigation: edit allowlist/`.def`/version script
  together and retain exact binary audits in every native job.
- CodeGraph can become stale. It was refreshed before M1.1 code changes; future slices must verify
  or refresh it again and must always confirm graph results against real source.
- Rollback is a normal revert of the future M1 implementation commit. The M0 checkpoint
  `19cb056` remains a clean buildable recovery point.

## Remaining implementation slices

### M1.3a: public image-option integration

This is the next implementation slice. Its scope is limited to:

- add the frozen Region and orientation declarations to the public C header while keeping
  `AIBC_ABI_VERSION` unchanged and `AIBC_V1_SCAN_OPTIONS_MIN_SIZE` frozen at the 16-byte M0 prefix;
- append the frozen ScanOptions fields and implement complete-field, nested-`struct_size` parsing
  without reading partial or absent fields;
- connect the already tested `NormalizedImage` and one 1 MiB `BoundedWorkspace` to each synchronous
  decode call;
- add the orientation-metadata capability bit, update the owned Mock plugin, and skip incompatible
  plugins deterministically for non-zero orientation;
- extend the C++17 wrapper and per-platform current-header ABI facts without changing or weakening
  any frozen M0 baseline or compatibility direction;
- retain exactly 18 SDK exports and the sole plugin export `aibc_plugin_query`.

M1.3a explicitly excludes trace structures, trace result ownership, new exported functions, CLI,
Worker 1.1, MCP 1.1, fixture changes, image-file decoding, new dependencies, and barcode algorithms.
It completes only after all six locally available native matrices, M0 compatibility tests, export
audits, Worker/MCP regressions, and ASan+UBSan remain green. Its implementation must be committed as
an independent checkpoint before M1.3b starts.

### M1.3b: trace ownership and export extension

M1.3b begins only after the M1.3a checkpoint is reviewed. It adds the bounded numeric basic-trace
model, ResultSet-owned trace storage/accessors, C++17 wrapper access, and the corresponding exact
PE/ELF export-control update from 18 to 20 SDK symbols. It does not include CLI, Worker, or MCP
protocol propagation; those remain later milestones.

The exact event values, structure layout, event order, timing policy, accessor behavior, ownership,
export delta, negative tests, and rollback boundary are frozen in
`docs/plans/20260717-m1-3b-trace-ownership.md`. That focused plan controls the M1.3b implementation;
later protocol milestones must not be pulled into its diff.

## Milestones

- [x] M1 contract and frozen M0 ABI/plugin compatibility tests; repository remains M0-buildable.
- [x] Checked plane/ROI/orientation normalization and call-local workspace with unit tests.
- [x] M1.3a additive public image options, C++ wrapper, Mock/plugin routing, and M0 compatibility.
- [x] M1.3b public/ownership/timing/export contract gate.
- [x] M1.3b trace ownership, C++ wrapper access, and exact 20-symbol export controls.
- [x] CLI and dual Worker 1.0/1.1 behavior with native schemas and negative tests.
- [x] MCP input/output propagation, fake-worker integration, and security/root regression tests.
- [x] Full native/MCP/sanitizer/fuzz/policy validation, independent reviews, diff audit, and Outcome.

## Outcome

### M1.1 completed on 2026-07-16

`M1-001` and the first milestone are complete. The four public headers were extracted byte-for-byte
from `19cb05625059d25d66cedc210f8b789cb27e4bdc` into the frozen baseline. `git ls-tree` and
`git hash-object` agree on all four source/baseline blob IDs: `c8909730` (`aibc.h`), `99e26660`
(`aibc.hpp`), `a5a1776` (`aibc_plugin.h`), and `c8b996c8` (`aibc_version.h`). The manifest also
checks their SHA-256 values on every supported test platform.

The M0 C11 client and M0 C++17 wrapper client link to the current SDK and both receive an owned,
empty ResultSet with `NO_SYMBOL`. The current Host loads the frozen-header M0 plugin and verifies
ABI negotiation, capability data, create/configure/self-test/decode/destroy lifecycle, and
no-symbol ownership. The frozen-header M0 Host loads the current Mock plugin, copies at most the M0
function-table size, and validates all M0 callbacks while ignoring any future tail. No production
source, current public header, export control, application, Worker, MCP source, or dependency was
changed; `git diff --exit-code HEAD -- CMakeLists.txt include src plugins apps services exports`
passes, as does
`git diff --exit-code 19cb05625059d25d66cedc210f8b789cb27e4bdc -- include/aibc`.

The cross-platform manifest freezes the exact 18 SDK exports, sole plugin export, status/pixel/
thread-model values, version and ABI constants, minimum structure sizes, calling convention, and
all public/plugin `sizeof`, `alignof`, and `offsetof` facts. MSVC and MinGW are recorded separately
as LLP64/cdecl profiles and Linux as an LP64/C-default profile. Their current structure layouts
happen to coincide, but validation selects only the active platform profile and never compares one
platform's sizes with another.

### Validation evidence

Final incremental builds and complete CTest suites used these commands:

```text
call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-debug --parallel
call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-release --parallel
cmake --build build/mingw-debug --parallel
cmake --build build/mingw-release --parallel
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-release --parallel
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-sanitized --parallel
ctest --test-dir build/msvc-debug --output-on-failure
ctest --test-dir build/msvc-release --output-on-failure
ctest --test-dir build/mingw-debug --output-on-failure
ctest --test-dir build/mingw-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-sanitized --output-on-failure
```

All six native matrices passed 18/18 tests: MSVC Debug, MSVC Release, MinGW Debug, MinGW Release,
WSL GCC Release, and WSL GCC Debug with ASan+UBSan. These suites include the four required M0/current
compatibility directions, ABI manifest, SDK/current-plugin/M0-plugin exports, current C/C++ ABI
tests, ownership/input tests, plugin lifecycle/conformance, CLI schema, Worker malformed-input, and
repository policy tests. The sanitized suite reported no ASan or UBSan finding.

Current MCP validation ran from `services/aibc-mcp` with `npm run typecheck`, `npm run lint`,
`npm run build`, `npm test`, and `npm run format:check`; every command passed and `npm test` passed
26/26. Current Worker regression and negative tests also passed in every native CTest matrix.

Release export audits ran `python tools/check_exports.py --library <artifact> --allow <allowlist>`
for MSVC and MinGW and the equivalent WSL command for ELF. Each SDK artifact exposed exactly 18
allowed symbols; the current Mock and frozen-header M0 plugin each exposed only
`aibc_plugin_query` on all three platforms. `python tools/check_policy.py --root .`, authored-source
`clang-format 19.1.1 --dry-run --Werror`, and `git diff --check HEAD` passed.

One initial MSVC incremental-build attempt was made from a terminal without the Visual Studio
developer environment and failed with `C1083` for missing `stddef.h`. This was an environment-only
failure: both builds passed after loading `VsDevCmd.bat`, and both complete MSVC suites then passed
18/18. Linux Clang and remote GitHub Actions were not run locally; no push was authorized. The WSL
GCC sanitizer run supplies the locally available ASan+UBSan evidence.

### Deviations, remaining risks, and next boundary

The implementation slice intentionally stopped after M1.1. ROI, orientation, strengthened Gray8
span behavior, workspace, trace, Worker/MCP 1.1, image decoding, and barcode algorithms remained
unimplemented. No new production dependency was added. The M1.1 checkpoint was committed locally
as `883a1cd4d292fb55032167d28ea20b24db30607a` with message
`test: freeze M0 ABI compatibility baseline`; it was not pushed, tagged, published, or released.

### M1.2 contract gate completed on 2026-07-16

The design and test contract for `M1-002` through `M1-005` is frozen in
`docs/M1_IMAGE_FOUNDATIONS_CONTRACT.md`. It resolves the previously ambiguous points before code:

- normalized ROI `data_size` is exactly the checked ROI span, never the source-buffer remainder;
- inline Region is the terminal ScanOptions ABI-v1 field, and the outer size must cover the nested
  claimed size before any present Region is accepted;
- ROI uses stored half-open coordinates before orientation, and normalization preserves stored
  width, height, stride, and orientation metadata without rotating or reading pixels;
- non-zero orientation routing is capability-gated, while unsupported plugins are skipped and an
  empty route remains owned `NO_SYMBOL`;
- the workspace is a non-stack, 1 MiB, per-call checked bump arena with deterministic exhaustion,
  alignment, mark/rewind, reset, ownership, and concurrency rules.

This gate changed documentation only. No public header, production source, export, plugin, app,
Worker, MCP, schema, dependency, fixture, or product-version change is part of it. It was committed
locally as `299bb2c` with message `docs: freeze M1.2 image foundation contract` and was not pushed,
tagged, published, or released.

### M1.2 internal foundation slice completed on 2026-07-16

The second milestone and the internal portions of `M1-002` through `M1-005` are complete. Internal
checked add, multiply, and alignment helpers now provide the arithmetic used by the unchanged M0
plane validator, zero-copy ROI normalization, and the workspace. `NormalizedImage` validates one
Gray8 plane, accepts only orientation metadata 0/90/180/270, applies an optional half-open stored
region, preserves stride and orientation, and narrows `data_size` to the exact checked ROI span. It
does not read, copy, rotate, or allocate storage for pixels.

`BoundedWorkspace` owns exactly 1 MiB of heap storage, is move-only, and implements checked aligned
bump allocation, exact-capacity exhaustion, mark/rewind, and reset. It rejects zero-size and
invalid alignment without moving the cursor. An internal-only storage-factory seam makes the
`OUT_OF_MEMORY` path deterministic in unit tests; no allocator or workspace type crosses the C or
plugin ABI. Eight concurrent test threads retain distinct workspace backing stores.

The new direct unit test covers checked-arithmetic overflow, padded full-image span, exact ROI
pointer/span, edge and one-pixel regions, all four orientations, malformed regions, coordinate and
span overflow, short buffers, format/size limits, workspace alignment/exhaustion/rewind/reset,
backing allocation failure, move-only ownership, and concurrent isolation. The same byte-oriented
harness is built both as an optional libFuzzer target and as a fixed CTest smoke corpus. No public
header, plugin Host, Mock plugin, C API decode path, export control, app, Worker, MCP, schema,
fixture format, dependency, product version, or barcode algorithm changed. CodeGraph was refreshed
to 60 files, 913 nodes, and 1,969 edges; its caller review and the real source confirm the new
normalization and workspace are not yet called by production decode.

Final builds and complete native suites used:

```text
cmd /c "call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-debug --parallel"
cmd /c "call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-release --parallel"
cmake --build build/mingw-debug --parallel
cmake --build build/mingw-release --parallel
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-release --parallel
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-sanitized --parallel
ctest --test-dir build/msvc-debug --output-on-failure
ctest --test-dir build/msvc-release --output-on-failure
ctest --test-dir build/mingw-debug --output-on-failure
ctest --test-dir build/mingw-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-sanitized --output-on-failure
```

All six final native matrices passed 20/20: MSVC Debug/Release, MinGW Debug/Release, WSL GCC
Release, and WSL GCC Debug with ASan+UBSan. The sanitizer suite reported no finding. Every suite
includes the existing M0 compatibility directions, ABI manifest, exact SDK/Mock/M0-plugin export
audits, C/C++ compile tests, CLI schema, Worker negative tests, policy, and the new unit and
fuzz-smoke tests.

Current MCP regression validation from `services/aibc-mcp` also passed `npm run typecheck`,
`npm run lint`, `npm run build`, `npm test` (26/26), and `npm run format:check`. Final
`clang-format 19.1.1 --dry-run --Werror`, `python tools/check_policy.py --root .`,
`git diff --check HEAD`, the M0 public-header comparison, and the production-scope guard passed.
The optional coverage-guided libFuzzer binary was not built or run because Linux Clang is not
installed locally; the shared harness compiled with MinGW and ran in all six CTest matrices,
including ASan+UBSan. Remote GitHub Actions were not run because no push was authorized.

The M1.2 implementation was committed locally as `253b89c` with message
`feat: add internal image foundations`; it was not pushed, tagged, published, or released. The next
safe task is M1.3a as bounded above. M1.3b trace work, CLI, Worker 1.1, MCP 1.1, image-file decoding,
and barcode algorithms remain outside that next slice.

### M1.3a completed on 2026-07-16

The additive image-option integration is complete. The public C11 header now declares the four
frozen orientation values, the 24-byte Region prefix, the frozen trace-level slot, and the
orientation-metadata capability bit. `aibc_v1_scan_options` is 48 bytes on each currently supported
64-bit profile, while `AIBC_V1_SCAN_OPTIONS_MIN_SIZE` remains the 16-byte M0 prefix and
`AIBC_ABI_VERSION` remains `0x00010000`. The independent current-header manifest records MSVC,
MinGW, and Linux facts separately and verifies that the export allowlists still match the frozen M0
set of exactly 18 SDK symbols and the sole plugin symbol `aibc_plugin_query`.

ScanOptions parsing now reads only complete fields, defaults absent fields, validates the nested
Region size against the checked outer extent, and ignores a well-formed unknown Region tail.
`AIBC_TRACE_BASIC` is deliberately rejected in this slice because trace structures, ownership, and
accessors remain M1.3b work. Each valid synchronous decode creates one 1 MiB call-local workspace,
places the normalized image view in it, applies the checked stored-coordinate ROI without copying
or rotating pixels, and routes on normalized dimensions. Non-zero orientation is sent only to a
plugin that advertises the capability bit; the current Host skips the frozen M0 plugin and still
returns an owned empty ResultSet, while the owned Mock advertises the bit and returns deterministic
`NO_SYMBOL` for all four orientations. The C++17 wrapper adds `Region` and `ScanOptions` value
wrappers without changing handle ownership or exposing an internal type.

Final native validation used these commands:

```text
call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-debug --parallel
call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-release --parallel
cmake --build build/mingw-debug --parallel
cmake --build build/mingw-release --parallel
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-release --parallel
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-sanitized --parallel
ctest --test-dir build/msvc-debug --output-on-failure
ctest --test-dir build/msvc-release --output-on-failure
ctest --test-dir build/mingw-debug --output-on-failure
ctest --test-dir build/mingw-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-sanitized --output-on-failure
```

All six native matrices passed 22/22 tests. This includes C11 and C++17 compile/run tests, all four
M0/current compatibility directions, both ABI manifests, SDK/Mock/M0-plugin binary export audits,
complete-field and nested-size negatives, normalized ROI routing, M0-plugin orientation skipping,
Mock capability/orientation coverage, CLI JSON Schema, malformed Worker input, policy checks, and
the existing fuzz smoke corpus. The sanitized Linux matrix reported no ASan or UBSan finding.

The unchanged MCP service was revalidated from `services/aibc-mcp` with `npm run typecheck`,
`npm run lint`, `npm run build`, `npm test`, and `npm run format:check`; all checks passed and the
test suite passed 26/26. Final local audits also passed `clang-format --dry-run --Werror`,
`python tools/check_policy.py --root .`, `git diff --check HEAD`, the frozen M0 baseline comparison,
and the no-change check for `exports/`. No dependency, fixture, trace behavior, export, CLI/Worker
protocol, MCP behavior, image-file decoder, or barcode algorithm was added. No push, tag, publish,
or release was performed. The next safe task is the separately reviewed M1.3b trace-ownership slice;
M1.4 and later protocol work must not begin before that checkpoint.

### M1.3b contract gate completed on 2026-07-17

The focused plan `docs/plans/20260717-m1-3b-trace-ownership.md` freezes `M1-006` before production
changes. It defines five stable numeric stages, the pointer-free 24-byte target event view, exact
event ordering, monotonic informational durations, the 64-event hard cap, ResultSet-owned storage,
copying accessors, the zero-clock/zero-allocation `trace=none` rule, and the exact two-name export
delta from 18 to 20 SDK symbols. It also freezes current-header ABI facts, M0 compatibility,
ownership/boundary/concurrency tests, and six-matrix validation requirements.

This contract gate changes documentation only. It does not enable `AIBC_TRACE_BASIC`, modify a
public header, production source, export control, plugin, CLI, Worker, MCP, schema, fixture,
dependency, product version, image decoder, or barcode algorithm. The M1.3a checkpoint `df45007`
remains the rollback anchor for the separately reviewed implementation.

### M1.3b completed on 2026-07-17

The focused Outcome in `docs/plans/20260717-m1-3b-trace-ownership.md` records the implementation,
exact commands, observed failures, fixes, validation, and limitations. Basic trace is now a
bounded, pointer-free, ResultSet-owned numeric record exposed through the C11 ABI and C++17 wrapper.
The SDK surface increased by only the two frozen accessors to exactly 20 exports; the ABI version,
plugin table, sole plugin export, CLI, Worker, MCP protocol, dependencies, fixtures, and barcode
behavior did not change.

All six local native matrices passed 24/24, including the WSL GCC ASan+UBSan matrix, and the MCP
suite passed 26/26 after removing a cold-start race from its generation-isolation fixture without
relaxing the independent queue/deadline assertion. Explicit MSVC, MinGW, and ELF audits confirmed
20 SDK exports and one Mock-plugin export. No push, tag, publish, or release was performed. M1.4
remains gated on a separate reviewed execution plan.

### M1.4 contract gate completed on 2026-07-17

The focused plan `docs/plans/20260717-m1-4-cli-worker-protocol.md` freezes the native portion of
`M1-007` before application or schema changes. It defines strict CLI ROI/orientation/trace syntax,
separate native schema 1.1 files, exact numeric trace JSON, and Worker 1.0/1.1 revision behavior.
Worker 1.0 remains unchanged; Worker 1.1 adds only the six frozen flat option scalars and returns a
matching 1.1 envelope/result. Current MCP production code and MCP schemas remain outside this
slice and continue using Worker protocol 1.0.

This gate changes documentation only. It does not modify production code, public/plugin ABI,
exports, schemas, fixtures, dependencies, product version, MCP behavior, image decoding, network
behavior, or barcode algorithms. The M1.3b checkpoint `c65f487` remains the rollback anchor.

### M1.4 completed on 2026-07-17

The focused Outcome in `docs/plans/20260717-m1-4-cli-worker-protocol.md` records the implementation,
observed command-environment failures, exact validation commands, and remaining limits. CLI
capabilities/decode now use schema 1.1 and expose the frozen Region, orientation, and basic-trace
options. Worker protocol 1.0 remains byte-shape compatible, while protocol 1.1 carries the same
options as bounded flat scalars and validates every response against revision-specific schemas.

All six local native matrices passed 24/24, including GCC ASan+UBSan, the unchanged MCP regression
passed 26/26, and explicit MSVC/MinGW/ELF audits retained exactly 20 SDK exports and one Mock-plugin
export. Public/plugin ABI, exports, dependencies, fixtures, MCP production behavior, image decoding,
network behavior, and barcode behavior did not change. The next safe boundary is a separately
planned M1.5 MCP 1.1 propagation slice; no push, tag, publish, or release was performed.

### M1.5 contract gate completed on 2026-07-17

The focused plan `docs/plans/20260717-m1-5-mcp-protocol.md` freezes the remaining MCP portion of
`M1-007` before service or schema changes. It defines three independent MCP schema 1.1 documents,
strict nested Region/orientation/trace inputs, exact flattening to Worker protocol 1.1, revision-aware
WorkerManager matching, adapter-generated 1.1 failures, bounded numeric trace output, and expanded
fake-Worker/security/negative tests.

The existing MCP v1.0 and Worker 1.0 schemas remain unchanged compatibility fixtures. This gate
changes documentation only; it does not modify production code, native/public/plugin ABI, exports,
dependencies, fixtures, source authority, image decoding, network behavior, or barcode algorithms.
The M1.4 checkpoint `f729a8b` remains the rollback anchor.

### M1.5 completed on 2026-07-17

The focused Outcome in `docs/plans/20260717-m1-5-mcp-protocol.md` records the implementation,
observed strict-schema startup failure and annotation-only fix, exact commands, validation, and
remaining limits. The same two MCP tools now publish strict schema 1.1, validate Region,
orientation, and basic trace before Worker access, flatten only the frozen Worker 1.1 fields, and
validate native plus MCP output before returning authoritative structured content. Compact text and
source authority remain unchanged.

The MCP suite passed 39/39 after the strict-schema fix, all six native matrices passed 24/24,
ASan+UBSan reported no finding, and explicit MSVC/MinGW/ELF audits retained exactly 20 SDK exports
and one Mock-plugin export. Existing schema 1.0 files, all four M0 header blobs, public/plugin ABI,
native runtime and Worker implementation, CLI, dependencies, fixtures, image decoding, network
behavior, and barcode behavior did not change. No push, tag, publish, or release was performed. The
final parent milestone remains open for a separate independent M1 closeout review rather than being
claimed by this focused main-Agent self-review.

### M1 closeout completed on 2026-07-17

The independent findings, narrowly scoped corrections, exact commands, observed environment-only
failures, final validation evidence, and remaining release boundary are recorded in
`docs/plans/20260717-m1-6-closeout-audit.md`. The four review tracks found no public ABI drift. They
did identify missing frozen-tail/full-manifest coverage, a sanitizer/fuzzer CI omission,
intermediate-link and ordinary/link root-swap path gaps, duplicate Worker response keys, secret-file
policy gaps, and several exact-limit negative-test gaps. Each was corrected without changing public
headers, plugin ABI, exports, schemas, versions, dependencies, fixtures, image decoding, network
behavior, or barcode behavior.

The final clean MSVC Debug/Release, MinGW Debug/Release, WSL GCC Release, and WSL GCC ASan+UBSan
matrices passed 25/25 each, for 150/150 tests. Windows and sanitized Linux plugin conformance each
passed 100 consecutive repetitions; the MCP suite passed 43/43 with typecheck, lint, build, and
format gates; all explicit PE/ELF export, 16-schema meta-validation, eight-schema strict Ajv,
policy, frozen-header, dependency, schema-1.0, workflow, and diff gates passed. Sanitizers reported
no finding.

M1 engineering is locally complete. Linux Clang, local clang-format 18, and remote GitHub Actions
were not executed locally, so no remote-CI claim is made. No push, tag, version bump, package,
signature, SBOM, publication, or release was performed. Those actions remain a separate release
readiness task requiring explicit authorization.
