# M1.4 CLI and Worker Protocol Execution Plan

## Goal

Complete the CLI and native-process portion of `M1-007`: carry the already implemented Region,
orientation, and basic trace options through `aibc decode` and a dual-version JSONL Worker without
bypassing the public C ABI. Add strict native schema 1.1 documents while preserving Worker protocol
1.0 request and response behavior.

The M1.3b checkpoint `c65f487a574f0b2b9c5a16738600b2e4bb6cf2dd` is the implementation base.

## Non-goals

- No MCP input, output, WorkerManager, tool, or MCP schema change. The current MCP adapter continues
  sending Worker protocol 1.0 and remains a regression gate.
- No public C ABI, C++ wrapper, plugin ABI, export-control, fixture-format, or product-version
  change.
- No CLI image-file support beyond the owned Gray8 fixture, no arbitrary URL/resource/base64 input,
  and no filesystem-root expansion.
- No native timeout simulation, asynchronous decode, in-flight cancellation, network behavior,
  image decoder, new production dependency, or barcode algorithm.

## Inputs and authority

- Requirements: `M1-007` and `M1-008` in
  `docs/plans/20260716-m1-image-foundations.md`.
- Public image semantics: `docs/M1_IMAGE_FOUNDATIONS_CONTRACT.md`.
- Trace semantics: `docs/plans/20260717-m1-3b-trace-ownership.md` and
  `docs/ABI_AND_PLUGIN.md`.
- Process and security boundaries: `docs/ARCHITECTURE.md`, `docs/MCP_CONTRACT.md`,
  `docs/SECURITY.md`, and `docs/QUALITY_GATES.md`.
- Existing compatibility anchors: native schema 1.0 files, Worker negative tests, CLI schema tests,
  the frozen M0 ABI suite, and exact export audits.

## Constraints

- Native implementation remains C++20 and calls only the stable C ABI for decode behavior.
- Machine stdout contains exactly one JSON object per CLI call or one JSON object per Worker input
  line. Operational text remains on stderr.
- Worker input remains a flat JSON object parsed by the bounded owned parser: 64 KiB line limit,
  strict UTF-8, duplicate-key rejection, no arrays/nested objects, at most 16 fields, and bounded
  scalar strings.
- Worker output remains capped at 16 MiB per line. Trace contains only Host-generated numbers and
  at most 64 events; payload, paths, pixels, diagnostics, and plugin strings never enter trace.
- All Region arithmetic and orientation validation remain in the public C ABI. CLI and Worker
  perform syntax/type/range checks, then pass the values through `aibc_v1_scan_options` and
  `aibc_v1_image_view`.
- No production dependency is added. Existing Python `jsonschema` remains test-only.

## Proposed design

### 1. Revision-specific native response model

Add an internal `NativeSchemaVersion` selector with exactly `V1_0` and `V1_1`. Response helpers use
the selector rather than accepting an arbitrary version string.

- Capabilities 1.0 and decode-result 1.0 remain byte-shape compatible with M0.
- Capabilities 1.1 adds required boolean feature flags `roi`, `orientation`, and `basic_trace`, all
  true, while retaining the existing flags and limits.
- Decode-result 1.1 retains every 1.0 field and adds a required `trace` array. Trace none, errors,
  and missing ResultSets produce `trace:[]`.
- Each trace event is a closed object containing numeric `stage`, `status`, `flags`, and
  `duration_ns`. There are at most 64 events. `flags` is zero. JSON duration is saturated at
  `9007199254740991` so the later Node/Ajv boundary never loses integer precision; the native C ABI
  value remains unchanged.
- CLI capabilities and decode always emit schema 1.1, including usage/startup errors. CLI self-test
  remains schema 1.0.

Add separate strict files:

- `schemas/native/capabilities.v1.1.schema.json`;
- `schemas/native/decode-result.v1.1.schema.json`;
- `schemas/native/worker-request.v1.1.schema.json`;
- `schemas/native/worker-response.v1.1.schema.json`.

The existing `*.v1.schema.json` files remain the protocol/schema 1.0 authority and are not widened.

### 2. CLI options

`aibc decode` accepts these optional single-use arguments:

- `--roi <x,y,width,height>`: exactly four comma-separated unsigned decimal `uint32_t` values,
  with non-zero width and height and no signs, whitespace, prefixes, or trailing text;
- `--orientation <0|90|180|270>`;
- `--trace <none|basic>`.

Defaults are full stored image, orientation zero, and trace none. The parsed orientation is written
to the loaded fixture ImageView; Region and trace are written to full-sized ScanOptions. Options on
`capabilities` or `self-test`, duplicates, missing values, and malformed syntax are usage errors
with exit code 2 and schema-valid protocol-pure output. Semantic image/Region failures retain the
existing status-to-exit-code mapping.

### 3. Dual Worker protocol

The Worker accepts exactly protocol `1.0` and `1.1`.

- Protocol 1.0 allowed fields, defaults, result shapes, error codes, and envelope version remain
  unchanged. A 1.0 request containing a 1.1-only field returns `unknown_field` in a 1.0 envelope.
- Protocol 1.1 `capabilities` and `shutdown` retain their existing method field sets.
- Protocol 1.1 `decode` adds optional flat scalars `roi_x`, `roi_y`, `roi_width`, `roi_height`,
  `orientation_degrees`, and `trace`.
- Region is either completely absent or all four ROI fields are present. x/y accept 0 through
  `UINT32_MAX`; width/height accept 1 through `UINT32_MAX`. Partial, wrong-type, negative, or
  overflowing Region values return `invalid_roi`.
- Orientation accepts only integer 0, 90, 180, or 270; otherwise `invalid_orientation`.
- Trace accepts only string `none` or `basic`; otherwise `invalid_trace`.
- Protocol 1.1 responses use envelope `protocol_version:"1.1"`; capabilities/decode results use
  native schema 1.1. Shutdown retains `{status:"ok"}` inside the matching 1.1 envelope.
- Once a recognized protocol string is parsed, request-specific errors use that revision. Missing,
  wrong-type, or unsupported protocol values fall back to the existing 1.0 null-ID
  `invalid_envelope` response.

The Worker still validates and opens only a Gray8 fixture below an allowlisted startup root. It
never invokes a shell or accesses internal C++ SDK types.

## File-level plan

- `docs/plans/20260716-m1-image-foundations.md`: record the M1.4 contract and completion state.
- `src/common/responses.*`: revision selector, capabilities 1.1 flags, and bounded trace serializer.
- `apps/aibc-cli/main.cpp`: strict option parsing and C ABI propagation.
- `apps/aibc-worker/main.cpp`: dual envelope routing and 1.1 field validation/propagation.
- `schemas/native/*.v1.1.schema.json`: strict revision-specific native schemas.
- `tests/integration/test_cli_schema.py`: schema 1.1 defaults/options/errors/stdout checks plus
  unchanged self-test 1.0.
- `tests/negative/test_worker_protocol.py`: 1.0 regression, 1.1 positive/boundary/negative/recovery,
  nested schema validation, EOF, shutdown, and broken-pipe coverage.
- `tests/CMakeLists.txt`: supply schema roots where needed without adding a production dependency.
- `fuzz/corpus/worker/*`: owned 1.1 valid and partial-ROI parser seeds.

## Tests and evidence

- CLI defaults and all three new options, combined valid options, basic no-symbol trace order,
  invalid syntax, duplicate/missing arguments, partial/out-of-bounds ROI, invalid orientation and
  trace, non-decode option rejection, exit codes, one-line LF-only stdout, and empty stderr.
- Worker 1.0 capabilities/decode/shutdown regression validated against existing schemas with no
  trace or added feature flags.
- Worker 1.1 capabilities/decode/shutdown validated against 1.1 envelope and nested schemas;
  defaults, full Region, four orientations, none/basic trace, and no-symbol trace are covered.
- Worker 1.1 duplicate, unknown, partial ROI, type/range/overflow, invalid orientation/trace,
  malformed JSON/UTF-8, exact and oversized lines, root/symlink escape, recovery, EOF, shutdown,
  and broken pipe.
- Existing M0 compatibility, ABI manifest, plugin lifecycle, C/C++ wrapper, CLI/Worker, MCP 26-test
  regression, export allowlists, policy, format, and diff checks remain green.
- Run MSVC Debug/Release, MinGW Debug/Release, WSL GCC Release, and WSL GCC ASan+UBSan builds and
  complete CTest suites. Linux Clang remains represented by CI unless installed locally.

## Risks and mitigations

- A shared serializer could accidentally upgrade Worker 1.0. The version selector is explicit and
  tests validate both revisions in one long-lived process.
- Partial ROI could acquire ambiguous defaults. All four fields are mandatory as a group; no field
  is inferred.
- JSON duration could exceed JavaScript's safe integer range. Only the JSON representation
  saturates; native trace ownership and timing remain unchanged.
- New CLI syntax could contaminate stdout. Every success and failure path is byte-checked.
- Protocol errors could reply with the wrong revision. Recognized versions are carried explicitly
  through every result/error helper and schema-tested.

Rollback is a normal revert of the future M1.4 implementation checkpoint; M1.3b commit `c65f487`
remains the recovery point.

## Milestones

- [x] Freeze CLI syntax, schema 1.1, Worker negotiation, compatibility, and test contracts.
- [x] Implement revisioned response serialization and strict native schemas.
- [x] Implement CLI options and Worker protocol 1.1 while preserving protocol 1.0.
- [x] Add CLI/Worker schema, boundary, recovery, and corpus tests.
- [x] Run all local quality gates, review the complete diff, and record Outcome.
- [x] Create an independent local M1.4 implementation checkpoint; do not push or release.

## Outcome

### M1.4 completed on 2026-07-17

The native application slice of `M1-007` is complete. CLI capabilities and decode now emit strict
schema 1.1. `aibc decode` accepts the frozen single-use Region, orientation, and trace options and
passes them only through the public C ABI. Self-test remains schema 1.0. The long-lived Worker now
accepts both protocol 1.0 and 1.1: 1.0 retains its original field set and response shape, while 1.1
adds only the six frozen flat option fields and returns matching 1.1 envelopes and native results.
Basic trace JSON is numeric, ResultSet-owned, capped by the C ABI at 64 events, and its duration is
saturated at JavaScript's maximum safe integer without modifying the native value.

Four separate Draft 2020-12 schema 1.1 documents were added without widening any 1.0 schema. The
CLI integration test now byte-checks protocol-pure one-line stdout and validates defaults, combined
options, semantic and syntactic Region failures, orientation, trace, exit codes, and schema 1.0
self-test compatibility. The Worker negative test validates both response revisions and their nested
native results in one process, including complete/partial/overflow Region, all four orientations,
trace none/basic, revision fallback, duplicate/unknown/malformed input, 64 KiB boundaries, recovery,
root and symlink escape, EOF, shutdown, and broken pipe. Three owned protocol 1.1 fuzz seeds cover
capabilities, a full decode request, and partial Region.

Final native validation used:

```text
& cmd.exe /d /s /c '"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul && cmake --build build/msvc-debug --config Debug --parallel'
& cmd.exe /d /s /c '"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul && cmake --build build/msvc-release --config Release --parallel'
cmake --build build/mingw-debug --parallel
cmake --build build/mingw-release --parallel
wsl.exe -- bash -lc '/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build /mnt/d/work/aibc_codex_bootstrap/product/build/wsl-gcc-release --parallel'
wsl.exe -- bash -lc '/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build /mnt/d/work/aibc_codex_bootstrap/product/build/wsl-gcc-sanitized --parallel'
ctest --test-dir build/msvc-debug -C Debug --output-on-failure
ctest --test-dir build/msvc-release -C Release --output-on-failure
ctest --test-dir build/mingw-debug --output-on-failure
ctest --test-dir build/mingw-release --output-on-failure
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-release --output-on-failure --timeout 120
wsl.exe --cd D:\work\aibc_codex_bootstrap\product -- env PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-sanitized --output-on-failure --timeout 120
```

All six matrices passed 24/24. The sanitizer matrix reported no ASan or UBSan finding. Each of the
four Windows configurations also passed
`ctest --test-dir <build> -R integration_plugin_conformance --repeat until-fail:100
--output-on-failure`. The unchanged MCP service passed `npm run typecheck`, `npm run lint`,
`npm test` (26/26, including its build), and `npm run format:check`.

Explicit `tools/check_exports.py` runs passed for MSVC, MinGW, and ELF: every SDK binary has exactly
20 allowlisted symbols and every Mock plugin has only `aibc_plugin_query`. The final checks also
passed `python tools/check_policy.py --root .`, Clang-format 19.1.1 dry-run over 51 authored C/C++
files, `git diff --check HEAD`, Draft 2020-12 meta-validation of all nine native schemas, the
four-file M0 checkpoint blob comparison, and a no-change guard over `include/`, `plugins/`,
`exports/`, and `services/`. Old Release and new Debug Workers produced three byte-identical 1.0
lines for capabilities, a decode source error, and shutdown.

One initial MSVC Debug build was invoked outside the Visual Studio developer environment and failed
with `C1083` for missing `stddef.h`; a first attempted `cmd.exe` wrapper was also misquoted and did
not launch `VsDevCmd.bat`. The correctly quoted developer-environment build then passed, followed by
all complete suites. These were command-environment failures, not source failures.

### Deviations, limits, and next boundary

There was no public or plugin ABI, export, dependency, fixture, MCP production/schema, image-file,
network, or barcode-algorithm change. Worker `deadline_ms` retains its existing bounded validation;
native timeout simulation and asynchronous cancellation remain non-goals. Linux Clang and remote
GitHub Actions were not run locally. The implementation checkpoint uses message
`feat: add CLI and Worker protocol 1.1`; it is not pushed, tagged, published, or released.

The next safe task is a separate M1.5 execution plan for the remaining MCP portion of `M1-007`:
strict MCP Region/orientation/trace input and 1.1 result validation over the bundled Worker. It must
retain root intersection, pre-spawn rejection, structured untrusted payload handling, and the
existing 1.0 compatibility fixtures. It must not add new source types, networking, image decoding,
or barcode algorithms.
