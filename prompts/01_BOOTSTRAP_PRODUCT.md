# Codex Task 01 — Bootstrap the Product Repository

Paste the following into Codex from the empty `aibc-product` repository.

---

You are bootstrapping a clean-room, standards-driven C/C++ barcode SDK. Read `AGENTS.md`, `PLANS.md`, and every file under `docs/` before modifying anything. Summarize the instruction sources you loaded, then create `docs/plans/<today>-bootstrap-product.md` and execute it.

This task is infrastructure only. Do not implement any barcode detection or decoding algorithm. Do not access or add ZBar, ZXing-C++, their source, tests, headers, package names, internal identifiers, or code-derived constants.

Goal:
Create a buildable M0 vertical skeleton with a stable C ABI, C++ wrapper, mock decoder plugin, JSON CLI, worker skeleton, MCP service skeleton, tests, CI, export controls, and documentation.

Required repository structure:
Follow `docs/REPO_LAYOUT.md`.

Native requirements:
1. CMake 3.24+.
2. Internal C++20; public C header must compile as C11 and C++.
3. Create `include/aibc/aibc.h` with:
   - ABI/version query;
   - opaque runtime/scanner/result handles;
   - status enum;
   - pixel format and image-view structures with `struct_size`;
   - scan options;
   - runtime/scanner create/release;
   - synchronous decode;
   - result-set size/get/release;
   - last-error access.
4. Use explicit pointer+length fields and explicit ownership.
5. C API catches all exceptions and returns deterministic status codes.
6. Add `aibc.hpp` as a small RAII wrapper without exposing internal types.
7. Implement strict input validation and checked arithmetic, but decoding may return `AIBC_STATUS_NO_SYMBOL`.
8. Add `aibc_plugin.h` and implement:
   - one exported query function;
   - host-owned result sink;
   - capability and thread-model declarations;
   - a mock plugin that returns no symbol and a valid self-test result.
9. Add plugin discovery by explicit configured path only. Do not scan arbitrary system directories.
10. Add Windows `.def` and ELF version script; CI must fail on unexpected exports.
11. Add a deterministic build-info object without embedding secrets or absolute paths.

CLI requirements:
1. Commands:
   - `aibc capabilities --json`
   - `aibc decode --input <path> --json`
   - `aibc self-test --json`
2. Machine JSON only on stdout; logs on stderr.
3. Stable exit codes.
4. JSON Schema files for capability and decode result.
5. At M0, decode can accept only raw Gray8 fixture format or return a clear unsupported-format error. Do not add PNG/JPEG dependencies yet.

Worker requirements:
- Long-lived JSONL request/response loop on stdio.
- Strict maximum line size.
- Request IDs.
- No shell execution.
- Mock decode through public C ABI.
- Clean shutdown.
- Protocol-only stdout.

MCP requirements:
1. Scaffold `services/aibc-mcp` using the current stable official TypeScript MCP SDK, pinned to an exact version in the lockfile.
2. Do not couple native build success to Node/TypeScript.
3. Implement only:
   - `barcode.capabilities`
   - `barcode.decode`
4. Initially call `aibc-worker`; do not use internal native classes.
5. Validate tool input/output with JSON Schema.
6. Mark decoded payload as untrusted data.
7. Implement stdio transport first.
8. stdout must contain MCP messages only.
9. Add integration tests using a fake/mock worker.

Tests:
- C header compile test.
- C++ wrapper compile test.
- invalid dimensions/strides/null pointers.
- result ownership.
- plugin ABI negotiation.
- mock plugin lifecycle and thread declaration.
- CLI JSON validation.
- worker malformed/oversized input.
- MCP tool schema and mock integration.
- no-symbol is a normal successful scan outcome.
- public export allowlist.

CI:
- Linux GCC and Clang.
- Windows MSVC.
- Debug and Release where practical.
- Linux ASan+UBSan.
- formatting check.
- CTest.
- TypeScript lint/test for MCP service.
- dependency/license inventory placeholder.
- forbidden-identifier scan for upstream project names in product source, excluding governance text that explicitly states the rule.

Constraints:
- No production dependency without an ADR.
- No network access in the native runtime.
- No image file decoder dependency.
- No arbitrary filesystem traversal.
- No generated code without checked-in generator and deterministic output.
- Do not silently weaken tests to get green CI.

Use bounded subagents for:
- C ABI/ABI review;
- CMake/CI;
- MCP schema/service;
- security/negative tests.
Keep the main agent responsible for integration and final review. Avoid overlapping file ownership between subagents.

Before declaring completion:
1. Build and run all available tests.
2. Run the export audit.
3. Review the complete diff for ABI, ownership, clean-room, security and portability issues.
4. Update the execution plan outcome with exact commands and results.
5. Produce a concise final report listing created contracts, tests, remaining M0 limitations and the next safe task.
Do not push or publish anything.
