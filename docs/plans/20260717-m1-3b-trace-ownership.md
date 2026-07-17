# M1.3b Trace Ownership Execution Plan

## Goal

Complete only `M1-006`: enable the already frozen `AIBC_TRACE_BASIC` option with a bounded,
payload-free numeric trace owned by `ResultSet`, expose it through two additive C ABI functions and
the C++17 wrapper, and expand the SDK export set from exactly 18 to exactly 20 symbols.

The M1.3a checkpoint `df45007b1dfc259c894b3cfcc0433144565db54f` is the implementation base.
`AIBC_ABI_VERSION` remains `0x00010000`; the plugin ABI and its sole export do not change.

## Non-goals

- No CLI trace option or JSON response change.
- No Worker 1.1, MCP 1.1, schema, fixture, or protocol change.
- No plugin ABI extension and no plugin-provided trace data.
- No image-file decoder, new production dependency, network behavior, or barcode algorithm.
- No product-version change; version 0.2.0 remains gated on the complete M1 release.
- No public trace builder, allocator, callback, mutable event API, or cross-call trace state.

## Inputs and authority

- Requirement: `M1-006` in `docs/plans/20260716-m1-image-foundations.md`.
- Architecture: `docs/ARCHITECTURE.md`, `docs/ABI_AND_PLUGIN.md`, `docs/SECURITY.md`, and
  `docs/QUALITY_GATES.md`.
- Compatibility: frozen M0 headers and manifest under `tests/abi/baselines/m0` and
  `tests/abi/m0_abi_manifest.json`.
- Current ABI facts: `tests/abi/m1_image_abi_manifest.json` at the M1.3a checkpoint.
- Export controls: `exports/aibc.allow`, `exports/aibc.def`, and `exports/aibc.map`.

## Constraints

- C11 ABI, C++17 header-only wrapper, C++20 internals.
- No STL, exceptions, third-party types, clocks, or allocator objects cross the ABI.
- Trace contains no pixels, payload bytes/text, paths, caller/plugin strings, raw diagnostics,
  secrets, hashes, addresses, thread IDs, or wall-clock timestamps.
- `trace=none` performs no clock read, trace reserve, or event append.
- Basic trace contains at most 64 events and uses only a monotonic duration source.
- ResultSet owns every event; Runtime, Scanner, plugin, workspace, and input lifetime are irrelevant
  after a successful decode returns.
- Output handles remain null on errors. Partial traces from a failed decode are destroyed and never
  exposed.

## Proposed design

### 1. Frozen public C ABI

Add a fixed-width stage type and five stable values:

| Constant | Value | Meaning |
|---|---:|---|
| `AIBC_TRACE_STAGE_INPUT_VALIDATION` | 1 | Scanner/options/cancellation preconditions accepted. |
| `AIBC_TRACE_STAGE_REGION_NORMALIZATION` | 2 | Image, plane, orientation, and ROI normalized. |
| `AIBC_TRACE_STAGE_PLUGIN_ROUTING` | 3 | Compatible plugins selected. |
| `AIBC_TRACE_STAGE_PLUGIN_DECODE` | 4 | One compatible plugin decode call completed. |
| `AIBC_TRACE_STAGE_FINAL_STATUS` | 5 | Final `OK` or `NO_SYMBOL` selected. |

The event view is:

```c
typedef uint32_t aibc_v1_trace_stage;

typedef struct aibc_v1_trace_event_view {
    uint32_t struct_size;
    aibc_v1_trace_stage stage;
    aibc_v1_status status;
    uint32_t flags;
    uint64_t duration_ns;
} aibc_v1_trace_event_view;
```

`AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE` ends at `duration_ns`. `flags` must be zero in M1.3b. The
current 64-bit MSVC, MinGW, and Linux facts are expected to be size 24, alignment 8, and offsets
0/4/8/12/16, but each platform profile is recorded and validated independently.

Add exactly these two exports:

```c
aibc_v1_status aibc_v1_result_set_get_trace_count(
    const aibc_v1_result_set* results, size_t* out_count);

aibc_v1_status aibc_v1_result_set_get_trace_event(
    const aibc_v1_result_set* results,
    size_t index,
    aibc_v1_trace_event_view* out_event);
```

The count accessor requires both pointers and writes the exact event count. The event accessor
requires a valid ResultSet, an in-range index, a non-null output, and
`out_event->struct_size >= AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE`. On success it copies only numeric
fields into caller storage using the existing extensible-output convention. On validation failure
it returns `INVALID_ARGUMENT` and does not expose an event.

Although the vector storage is ResultSet-owned, the returned event has no pointer and is a copied
numeric snapshot. Callers must not race any accessor with ResultSet release.

### 2. Event sequence and timing

For a successful decode with `AIBC_TRACE_BASIC`, events appear in this exact order:

1. one `INPUT_VALIDATION` event with status `OK`;
2. one `REGION_NORMALIZATION` event with status `OK`;
3. one `PLUGIN_ROUTING` event with status `OK`;
4. one `PLUGIN_DECODE` event for each plugin actually called, with that callback's accepted
   `OK` or `NO_SYMBOL` status;
5. one `FINAL_STATUS` event whose status equals the returned `OK` or `NO_SYMBOL`.

Skipped plugins do not create decode events. With the existing 16-plugin limit, the current path
produces at most 20 events. The recorder nevertheless enforces the general 64-event cap. An
attempted event beyond the cap is dropped and adds at most one ResultSet-owned host diagnostic with
code `LIMIT_EXCEEDED` and the fixed message `trace event limit reached`; it never incorporates
caller or plugin text.

Each duration is measured with a monotonic clock around only its named stage. If a test clock moves
backward, duration is clamped to zero. Durations are informational; tests assert event order,
status, bounds, and clock-use policy, never an exact non-zero value.

Invalid input, cancellation before decode, plugin failure, allocation failure, and other negative
statuses retain the existing null-output contract. Any partial trace is destroyed and inaccessible.

### 3. Internal ownership

- Add a fixed-field internal `TraceEventData` vector to `ResultData`.
- A call-local recorder is enabled only for `AIBC_TRACE_BASIC` and reserves the fixed 64-event cap
  before the first clock read.
- The recorder accepts an internal monotonic clock function seam so unit tests can prove that
  `AIBC_TRACE_NONE` performs zero clock reads.
- Compatible plugin pointers are selected during the routing stage into bounded call-local
  workspace storage; plugin ordering and existing thread-model dispatch remain unchanged.
- Events are appended directly to ResultSet-owned storage. No pointer into the call-local workspace
  survives decode.

### 4. C++17 wrapper

- `ScanOptions::trace_level(aibc_v1_trace_level)` sets the already present ABI field.
- `TraceEvent` is a small value wrapper over `aibc_v1_trace_event_view` with numeric accessors only.
- `ResultSet::trace_count(size_t&)` and `ResultSet::trace_event(size_t, TraceEvent&)` forward to the
  C ABI and remain `noexcept`.
- Existing move-only handle ownership is unchanged.

### 5. Export and ABI controls

- Add the two names to `aibc.allow`, `aibc.def`, and the `AIBC_1.0` ELF version-script block.
- Keep `AIBC_ABI_VERSION`, the version-script node, calling convention, existing symbol signatures,
  M0 header snapshot, and plugin export unchanged.
- Extend the current-header manifest to exactly 20 unique SDK exports and the new constants/layout.
  It must prove that the original ordered 18-name M0 set remains a subset and that the only added
  names are the two trace accessors.

## File-level plan

- `include/aibc/aibc.h`, `include/aibc/aibc.hpp`: additive trace view, accessors, and wrapper.
- `src/core/internal.hpp`, new `src/core/trace.*`: owned event data and bounded recorder.
- `src/core/scan_options.cpp`, `src/c_api/aibc.cpp`: accept Basic, record stages, and expose accessors.
- `exports/aibc.{allow,def,map}`: exact 20-symbol surface.
- `tests/abi/m1_image_abi_*`, C/C++ compile tests: current ABI facts and wrapper coverage.
- New unit/integration tests plus `tests/CMakeLists.txt`: clock policy, ordering, ownership,
  boundaries, concurrency, and null/short/output cases.
- `docs/ABI_AND_PLUGIN.md` and both M1 execution plans: public semantics and final evidence.

## Tests and evidence

- `trace=none`: zero events, zero injected clock reads, existing M0 behavior unchanged.
- `trace=basic`: exact ordered stages, final status match, plugin-attempt count, flags zero, and no
  strings or pointer fields.
- ResultSet trace survives Runtime/Scanner/plugin/workspace teardown and ResultSet moves.
- Null ResultSet/output, out-of-range index, short output structure, exact minimum size, oversized
  caller structure, and unknown trace-level negatives.
- Concurrent decode traces remain independent under reentrant, instance-serial, and global-serial
  plugin models.
- M0 C/C++ clients and M0/current plugins retain all four compatibility directions.
- MSVC Debug/Release, MinGW Debug/Release, WSL GCC Release, and WSL GCC ASan+UBSan builds and CTest.
- SDK binary export audit reports exactly 20; current and M0 plugins report exactly one.
- Unchanged Worker negative tests and MCP typecheck/lint/build/test/format checks remain green.
- `clang-format --dry-run --Werror`, repository policy, frozen M0 baseline comparison,
  `git diff --check`, and complete diff review.

## Risks and mitigations

- Timing can be mistaken for deterministic output. Durations are explicitly informational and are
  excluded from exact-value tests.
- Trace can leak untrusted data. The ABI has no text or byte pointer and plugins cannot emit events.
- An accessor can drift across PE/ELF. All three controls and binary allowlist tests change in one
  implementation checkpoint.
- Result lifetime can be misunderstood. Storage is ResultSet-owned; accessors copy numeric values,
  and concurrent release remains caller misuse.
- A clock or vector allocation can affect the default path. The recorder performs neither when
  disabled, proven through an injected counter.

Rollback is a normal revert of the future M1.3b implementation commit; the M1.3a checkpoint remains
the recovery point.

## Milestones

- [x] Freeze the M1.3b public, ownership, timing, export, and test contract.
- [x] Implement the bounded internal recorder and integrate decode stages.
- [x] Add the C/C++ surface and exact 20-symbol controls.
- [x] Add ABI, ownership, boundary, concurrency, and regression tests.
- [x] Run all local quality gates, review the complete diff, and record Outcome.
- [x] Create the independent local M1.3b implementation checkpoint; do not push or release.

## Outcome

M1.3b is complete. `AIBC_TRACE_BASIC` now records the five frozen Host stages into ResultSet-owned
numeric storage, with one decode event per invoked plugin and a hard 64-event recorder cap. The
default `AIBC_TRACE_NONE` path performs no trace reserve, append, or clock read. The C11 ABI and
C++17 wrapper expose copied event values without pointers; the ABI version and plugin ABI remain
unchanged. PE and ELF controls now contain exactly the two approved additions for 20 SDK exports,
while the Mock plugin still exposes only `aibc_plugin_query`.

The implementation adds deterministic clock/cap tests, C/C++ compile and runtime coverage,
ResultSet lifetime and oversized-output canaries, invalid level/null/short/range negatives, exact
event-order checks with and without a plugin, and concurrent trace checks for reentrant,
instance-serial, and global-serial plugins. The frozen M0 clients and both M0/current plugin
directions remain covered. A conformance fixture bug discovered by the new reentrant test was
corrected: overlap is legal for `REENTRANT` and remains a failure for the two serial models.

Final native validation used:

```text
cmd /c "call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 >nul && cmake --build build\msvc-debug --parallel 2"
cmd /c "call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 >nul && cmake --build build\msvc-release --parallel 2"
cmake --build build/mingw-debug --parallel 2
cmake --build build/mingw-release --parallel 2
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-release --parallel 2
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-sanitized --parallel 2
ctest --test-dir build/msvc-debug --output-on-failure --timeout 120
ctest --test-dir build/msvc-release --output-on-failure --timeout 120
ctest --test-dir build/mingw-debug --output-on-failure --timeout 120
ctest --test-dir build/mingw-release --output-on-failure --timeout 120
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-release --output-on-failure --timeout 120
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-sanitized --output-on-failure --timeout 120
```

All six matrices passed 24/24 tests. The sanitized matrix reported no ASan or UBSan finding. The
four Windows matrices also passed `integration_plugin_conformance --repeat until-fail:100` after
the fixture correction. Every native suite includes the C11 and C++17 tests, all four M0
compatibility directions, current and frozen ABI manifests, CLI schemas, malformed Worker input,
plugin lifecycle/conformance, fuzz smoke, repository policy, and binary export checks.

The unchanged MCP production service passed `npm run typecheck`, `npm run lint`, `npm run build`,
`npm test`, and `npm run format:check`; the final test run passed 26/26. Two earlier full MCP runs
exposed a test-fixture startup race: a 50 ms first-generation deadline could kill a cold Node child
before it consumed the request and wrote the one-shot marker. That generation-isolation test now
allows 500 ms for the deliberate first timeout; the separate 50 ms queue/deadline test and all
behavioral assertions remain unchanged.

Explicit `tools/check_exports.py` audits passed for MSVC, MinGW, and ELF: each SDK has exactly 20
symbols and each Mock plugin exactly one. Clang-format 19.1.1 dry-run, repository policy,
`git diff --check HEAD`, JSON parsing, complete diff review, and a per-file M0 checkpoint blob
comparison passed. An initial MSVC Debug incremental run displayed RTC stack corruption around the
plugin sink context; a full `--clean-first` rebuild removed the stale mixed-layout objects, after
which the minimal M0 C client exited 0 and the complete Debug suite passed. No source-level memory
fault reproduced, including under ASan+UBSan.

No CLI/Worker/MCP protocol field, plugin ABI, fixture format, production dependency, image decoder,
network behavior, or barcode algorithm was added. Linux Clang and remote GitHub Actions were not
run locally. The implementation is recorded as an independent local checkpoint with message
`feat: add bounded basic trace`; it was not pushed, tagged, published, or released. The next safe
boundary is a separately frozen M1.4 protocol-propagation plan; it must not begin implicitly.
