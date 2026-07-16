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
- `tests/abi/baseline/m0/include/aibc/*`: check in the owned M0 public/plugin header snapshot solely
  for compatibility builds.
- `tests/abi/*`, `tests/unit/*`, `tests/integration/*`, `tests/negative/*`: add ABI layout,
  M0-client/M0-plugin compatibility, ROI/orientation, workspace, ownership, protocol, and trace
  tests.
- `fuzz/fuzz_gray8_fixture.cpp`, new option/region fuzz target, and corpora: cover extension sizes,
  region arithmetic, orientations, and trace selection.
- `CMakeLists.txt`, `tests/CMakeLists.txt`, CI workflows, `docs/M0_CONTRACTS.md`, a new M1 contract
  document, README, and dependency notices: wire targets and document the additive contract.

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
- The current CodeGraph index was generated before M0 implementation and may be stale. Before M1
  code changes, verify or refresh it under user control; always confirm changes against real source.
- Rollback is a normal revert of the future M1 implementation commit. The M0 checkpoint
  `19cb056` remains a clean buildable recovery point.

## Milestones

- [ ] M1 contract and frozen M0 ABI/plugin compatibility tests; repository remains M0-buildable.
- [ ] Checked plane/ROI/orientation normalization and call-local workspace with unit tests.
- [ ] Additive C ABI, C++ wrapper, Mock/plugin routing, trace ownership, and exact export controls.
- [ ] CLI and dual Worker 1.0/1.1 behavior with native schemas and negative tests.
- [ ] MCP input/output propagation, fake-worker integration, and security/root regression tests.
- [ ] Full native/MCP/sanitizer/fuzz/policy validation, independent reviews, diff audit, and Outcome.

## Outcome

Pending implementation and validation. Record exact commands, pass/fail/not-run results, deviations,
remaining risks, export counts, ABI compatibility evidence, and follow-up requirement IDs here.
