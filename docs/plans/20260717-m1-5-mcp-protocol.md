# M1.5 MCP Protocol 1.1 Execution Plan

## Goal

Complete the MCP portion of `M1-007`: expose the already frozen Region, orientation, and basic
trace options through the two-tool stdio MCP service, send only validated flat Worker protocol 1.1
requests, and validate strict schema 1.1 results before returning authoritative structured content.

The M1.4 implementation checkpoint `f729a8b` is the base and rollback anchor.

## Non-goals

- No public C ABI, C++ wrapper, plugin ABI, native source, CLI, Worker implementation, export
  control, fixture format, product version, or dependency change.
- No new MCP tool, resource, prompt, transport, source descriptor, artifact store, network access,
  image decoder, barcode algorithm, geometry, or validation result.
- No arbitrary path, URL, resource, artifact, base64, PNG, JPEG, WebP, camera, or video support.
- No Worker pool, background retry, native timeout simulation, or in-flight plugin termination.
- No weakening or replacement of Worker 1.0, M0 compatibility, root, output-size, malformed-output,
  prompt-injection, or sanitizer gates.

## Inputs and authority

- Requirements `M1-007` and `M1-008` in
  `docs/plans/20260716-m1-image-foundations.md`.
- Native protocol 1.1 contract and schemas from
  `docs/plans/20260717-m1-4-cli-worker-protocol.md` and `schemas/native/*.v1.1.schema.json`.
- MCP revision 2025-11-25, transport/tool/root behavior in `docs/MCP_CONTRACT.md`, and the pinned
  release/dependency manifests under `services/aibc-mcp`.
- Security and quality gates in `docs/SECURITY.md` and `docs/QUALITY_GATES.md`.
- Existing fake-Worker, stdio integration, WorkerManager, root-revocation, malformed-output,
  prompt-injection, and 26-test MCP suite.

## Constraints

- Keep exactly `barcode.capabilities` and `barcode.decode`, with their current annotations and
  compact text shape. `structuredContent` remains authoritative.
- The MCP service uses only the long-lived Worker subprocess. It does not import or access native
  C++ types and does not bypass the public C ABI path behind the Worker.
- Ajv 2020 remains strict/all-errors with no coercion, default insertion, additional-field removal,
  or remote `$ref`. Invalid tool input is rejected before Worker creation or write.
- Root intersection, canonical regular-file validation, symlink/reparse/UNC/device/ADS rejection,
  absolute argv arrays, `shell:false`, hidden Windows processes, minimal environment, line limits,
  deadlines, and stderr suppression remain unchanged.
- Region uses unsigned `uint32` coordinates, non-zero dimensions, and a closed complete object.
  Semantic image bounds remain authoritative in the native C ABI.
- Trace remains host-generated numeric metadata only. It never enters compact text, logs, prompts,
  tool descriptions, or payload fields and is capped at 64 events.
- No production dependency or lockfile change.

## Proposed design

### 1. MCP schema 1.1

Add three self-contained Draft 2020-12 schemas without changing the existing v1.0 files:

- `barcode.capabilities.output.v1.1.schema.json`: schema version 1.1 and required `roi`,
  `orientation`, and `basic_trace` feature flags;
- `barcode.decode.input.v1.1.schema.json`: retain the current source/profile/symbology/limit shape
  and add optional closed `region`, optional `orientation_degrees`, and `trace: none|basic`;
- `barcode.decode.output.v1.1.schema.json`: retain every result field and add required bounded
  numeric `trace`.

The unchanged empty capabilities input schema remains the tool input authority. Existing MCP v1.0
schemas stay checked in as compatibility fixtures and are not widened.

The Region object contains exactly `x`, `y`, `width`, and `height`. x/y are integers from 0 through
4294967295; width/height are integers from 1 through 4294967295. Orientation is exactly 0, 90, 180,
or 270. Trace is exactly `none` or `basic`; omission means none.

### 2. Worker protocol negotiation

The MCP service sends protocol 1.1 for capabilities and decode and loads only the native Worker
request/response 1.1 schemas for production calls. WorkerManager accepts both 1.0 and 1.1 for its
direct compatibility tests, records the expected revision in each pending request, and rejects a
response whose revision, request ID, or type differs. Clean shutdown uses the revision most recently
used by that Worker generation.

Capabilities results are validated as native 1.1, receive only the existing adapter-version
override, and are then validated against MCP capabilities output 1.1. Adapter-generated capability
failures are schema 1.1 and advertise the three supported protocol features.

### 3. Decode mapping and output

After strict MCP validation, supported local-file resolution, root intersection, and regular-file
checks, the adapter creates a Worker 1.1 decode request with the current path, symbol limit, and
deadline fields. Optional values map as follows:

- `region.x/y/width/height` to `roi_x/roi_y/roi_width/roi_height` as an all-or-none group;
- `orientation_degrees` to the same flat Worker field;
- `trace` to the same flat Worker field.

Omitted options stay omitted and use the Worker/native defaults. The adapter never transforms ROI
coordinates, rotates/copies pixels, or interprets trace durations.

Every Worker result must match protocol 1.1, request ID, Worker envelope schema, native decode 1.1,
and MCP decode output 1.1. Adapter-generated decode failures use schema 1.1 with `trace:[]`. Compact
text remains `{status,request_id,symbol_count}` and does not repeat trace or payload.

## File-level plan

- `docs/plans/20260716-m1-image-foundations.md`: record the M1.5 gate and completion.
- `schemas/mcp/*.v1.1.schema.json`: add the three strict MCP schemas.
- `services/aibc-mcp/src/index.ts`: load 1.1 schemas, build Worker 1.1 requests, emit 1.1 failures,
  and validate native/MCP results.
- `services/aibc-mcp/src/worker-manager.ts`: revision-aware pending response and shutdown matching.
- `services/aibc-mcp/test/fake-worker.mjs`: echo request revision, return bounded 1.1 fixtures, capture
  option mapping, and provide malicious revision/trace modes.
- `services/aibc-mcp/test/mcp.test.mjs`: exact tools/list schemas, pre-spawn negatives, option
  propagation, defaults, trace trust/text isolation, root behavior, and malformed-output mapping.
- `services/aibc-mcp/test/worker-manager.test.mjs`: direct 1.0 compatibility and 1.1 revision tests.

## Required tests

- `tools/list` exposes only the same two tools, annotations remain exact, and published schemas are
  the new closed 1.1 definitions.
- Capabilities success/error paths validate schema 1.1 and advertise all three features.
- Decode defaults and a combined Region/orientation/basic-trace request map exactly to one Worker
  1.1 line; all four orientations and trace none/basic are accepted.
- Partial/extra/wrong-type/negative/overflow Region, invalid orientation/trace, unsupported profile,
  and unknown top-level fields are rejected before Worker startup/write.
- Unsupported source kinds retain their deterministic unavailable/unsupported results and do not
  expand file or network authority.
- Worker wrong revision/ID, malformed envelope/result, trace with unknown stage/status/flags,
  unsafe duration, extra event fields, 65 events, crash, timeout, invalid UTF-8, multiline, and
  oversized output all fail closed as schema-valid `worker_failed` or `deadline_exceeded` results.
- Root intersection/revocation, symlink escape, prompt-injection-as-untrusted-data, compact-text
  isolation, concurrent request IDs, minimal environment, generation isolation, EOF, and clean
  revision-matched shutdown remain green.
- MCP typecheck, lint, build, tests, format, schema meta-validation, policy, secret/forbidden-name,
  diff, and complete review pass.
- All six existing native build/CTest matrices, ASan+UBSan, M0 compatibility, Worker protocol
  1.0/1.1, and explicit MSVC/MinGW/ELF export audits remain green.

## Risks and mitigations

- A hard-coded Worker revision could accept a mismatched response. Pending requests carry the exact
  expected revision and fake-Worker tests exercise both versions and wrong-version output.
- Nested Region could be partially defaulted or coerced. It is a closed required-four-field object;
  Ajv coercion/default/removal remain disabled and mapping occurs only after validation.
- Trace could leak or amplify untrusted data. Only bounded numeric events pass strict schemas and
  trace is excluded from text, logs, descriptions, prompts, and subprocess diagnostics.
- An MCP schema upgrade could erase legacy evidence. Existing v1.0 schemas and WorkerManager 1.0
  tests remain unchanged and green.
- Root changes could race with requests. The existing serialized root synchronization and Worker
  generation replacement remain the only path to subprocess access.

Rollback is a normal revert of the future implementation checkpoint; `f729a8b` remains the clean
M1.4 recovery point.

## Milestones

- [x] Freeze MCP input/output, Worker revision, mapping, security, and test contracts.
- [ ] Add strict MCP schema 1.1 documents without widening v1.0.
- [ ] Implement WorkerManager revision matching and MCP Worker 1.1 propagation.
- [ ] Add fake-Worker, stdio, malformed-trace, pre-spawn, and compatibility tests.
- [ ] Run full local quality gates and review the complete diff.
- [ ] Record Outcome and create an independent local M1.5 checkpoint; do not push or release.

## Outcome

To be completed after implementation with exact commands, results, deviations, remaining risks,
and the next safe requirement boundary.
