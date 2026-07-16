# M0 Bootstrap Product Execution Plan

## Goal
Deliver a buildable M0 SDK skeleton with a stable C ABI, C++17 wrapper, mock decoder plugin, deterministic JSON CLI, bounded JSONL worker, TypeScript MCP adapter, tests, CI, sanitizers, and exact export controls.

## Non-goals
- No barcode detection, sampling, parsing, checksum, ECC, or decoding algorithm.
- No image-file decoder, camera, GUI, native networking, remote MCP, production plugin signing, or arbitrary plugin discovery.
- No access to or dependency on prohibited upstream barcode implementations or their artifacts.

## Inputs and authority
- `AGENTS.md`, `PLANS.md`.
- `docs/ARCHITECTURE.md`, `docs/ABI_AND_PLUGIN.md`, `docs/MCP_CONTRACT.md`.
- `docs/SECURITY.md`, `docs/QUALITY_GATES.md`, `docs/REPO_LAYOUT.md`.
- MCP protocol revision 2025-11-25 and official TypeScript SDK 1.29.0.

## Constraints
- Clean-room implementation and owned test data only.
- Internal C++20, public C11 ABI, C++17 wrapper.
- Opaque handles, fixed-width status values, `struct_size`, explicit lengths and ownership.
- No exception, STL, vendor, or third-party type across ABI/IPC/MCP boundaries.
- Native core has no Node, MCP, image decoder, or network dependency.
- Protocol stdout is machine data only; diagnostics use stderr.
- Plugin paths and MCP filesystem roots are explicit and bounded.

## Proposed design
- Shared native library `aibc` owns the stable `aibc_v1_*` ABI and delegates to an internal C++20 core/plugin host.
- Plugins expose only `aibc_plugin_query`; the host validates the ABI table, copies capability metadata, enforces the declared thread model, and copies result-sink data into host-owned storage.
- The mock plugin declares Gray8 support and always returns `NO_SYMBOL`.
- CLI and worker use a strict owned Gray8 fixture format. The worker accepts a bounded flat JSONL protocol and invokes only the public C ABI.
- The MCP stdio adapter validates checked-in JSON Schemas, supervises the worker without a shell, and exposes only `barcode.capabilities` and `barcode.decode`.

## File-level plan
- Add CMake modules, public headers, internal core/plugin host, mock plugin, CLI and worker.
- Add native/MCP schemas, ABI/export maps, test fixtures and validation scripts.
- Add the TypeScript MCP service, dependency ADR, release manifest and CI workflows.
- Add public M0 contract/build documentation and dependency/license inventory.

## Tests and evidence
- C11 and C++ header compile/link tests, C++17 RAII test.
- Image validation, checked arithmetic, ownership and cancellation tests.
- Plugin ABI negotiation, explicit loading, thread declarations and lifecycle tests.
- CLI JSON Schema, Worker malformed/oversized input and protocol-purity tests.
- MCP schema and fake-worker integration tests.
- Linux ASan/UBSan, exact Windows/ELF export audit, formatting and policy scans.

## Risks and mitigations
- A handwritten general JSON parser would be risky; the worker protocol is deliberately flat, bounded, fuzzed, and rejects nested data.
- An in-process plugin can still crash its host; M0 loads only the owned mock plugin and records full isolation as deferred.
- Remote GitHub CI cannot be executed without pushing; all locally available builds/tests are run and the limitation is reported accurately.

## Milestones
- [x] Repository baseline and build skeleton.
- [x] Stable native ABI and wrapper.
- [x] Mock plugin, CLI and worker.
- [x] MCP adapter, schemas and tests.
- [x] CI, sanitizers, export/policy gates.
- [x] Full validation, diff review and outcome record.

## Outcome

### Delivered

- Initialized `main` and committed only the pre-existing specification skeleton as baseline
  `f80a9d88f8716a73877f4ebae9814c07fa5cc783` (`chore: establish bootstrap specification
  baseline`). The M0 implementation remains uncommitted.
- Added the CMake targets `aibc_core`, `aibc`, `aibc_cpp`, `aibc_mock_decoder`, `aibc_cli`, and
  `aibc_worker`, with C++20 internals, a C11 ABI, and a C++17 header-only wrapper.
- Added the v1 opaque-handle API, ownership rules, bounded TLS error storage, plugin ABI
  negotiation, all four declared thread models, deterministic rejection of process-isolated
  plugins, host-owned result copying, and the owned no-symbol Mock plugin.
- Added the strict Gray8 fixture, the three JSON CLI commands, bounded/recovering JSONL Worker,
  checked-in JSON Schemas, and the Node 22 MCP adapter exposing only `barcode.capabilities` and
  `barcode.decode` through the Worker boundary.
- Added Windows `.def`, ELF version scripts, matching allowlists, sanitizer/fuzz targets,
  GCC/Clang/MSVC CI, policy gates, dependency records, and native/Worker/MCP negative tests.
- Four bounded read-only reviews covered the C ABI, CMake/CI, MCP, and security/negative-test
  surfaces. Their findings were integrated before the final validation.

### Validation environment

- Windows host: CMake 4.2.0, MinGW GCC 13.1.0, MSVC 19.43.34810, Python 3.12.10, Node
  22.23.1.
- WSL Ubuntu: GCC 11.4.0, Python 3.10.12, build-local CMake 3.31.8. The local CMake archive SHA-256
  was `630615D8E98AC33EBA7FBE472626DFF5C899C85AF3C024585AE109166A6909D0`.
- WSL schema tests used the pinned build-local packages in `build/toolchain/wsl-python` through
  `PYTHONPATH`; this directory and the CMake archive are ignored validation artifacts, not product
  inputs.

### Commands and results

- MinGW Debug and Release:

  ```powershell
  cmake --build build/mingw-debug --parallel 2
  ctest --test-dir build/mingw-debug --output-on-failure
  cmake --build build/mingw-release --parallel 2
  ctest --test-dir build/mingw-release --output-on-failure
  ```

  Both configurations passed 12/12 tests.

- MSVC Debug and Release used a VS 2022 developer environment and a clean rebuild to avoid the
  local Ninja dependency-prefix encoding issue described below:

  ```powershell
  cmd.exe /d /c "call \"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat\" -arch=x64 -host_arch=x64 && cmake --build build\msvc-debug --config Debug --clean-first --parallel 2"
  ctest --test-dir build/msvc-debug -C Debug --output-on-failure
  cmd.exe /d /c "call \"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat\" -arch=x64 -host_arch=x64 && cmake --build build\msvc-release --config Release --clean-first --parallel 2"
  ctest --test-dir build/msvc-release -C Release --output-on-failure
  ```

  Both configurations passed 12/12 tests. Debug and Release lifecycle tests were also launched
  concurrently after their temporary files became PID-specific; both passed.

- WSL GCC Release and GCC ASan+UBSan:

  ```bash
  cmake --build build/wsl-gcc-release -j2
  PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ctest --test-dir build/wsl-gcc-release --output-on-failure
  cmake --build build/wsl-gcc-sanitized -j2
  PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --test-dir build/wsl-gcc-sanitized --output-on-failure
  ```

  Both configurations passed 12/12 tests. No ASan or UBSan finding was emitted. The global-serial
  plugin conformance test additionally passed 100 consecutive runs:

  ```bash
  ctest -R integration_plugin_conformance --repeat until-fail:100 --output-on-failure
  ```

- MCP locked install and full validation:

  ```powershell
  npm ci --ignore-scripts
  npm run typecheck
  npm run lint
  npm run build
  npm test
  npm run format:check
  ```

  The install audited 175 packages with 0 vulnerabilities. Typecheck, lint, build, and formatting
  passed; Node's test runner passed 26/26 tests.

- Explicit export audits:

  ```powershell
  python tools/check_exports.py --library build/msvc-release/aibc.dll --allow exports/aibc.allow
  python tools/check_exports.py --library build/msvc-release/aibc_mock_decoder.dll --allow exports/aibc_mock_decoder.allow
  python tools/check_exports.py --library build/mingw-release/aibc.dll --allow exports/aibc.allow
  python tools/check_exports.py --library build/mingw-release/aibc_mock_decoder.dll --allow exports/aibc_mock_decoder.allow
  ```

  ```bash
  python3 tools/check_exports.py --library build/wsl-gcc-release/libaibc.so.0.1.0 --allow exports/aibc.allow
  python3 tools/check_exports.py --library build/wsl-gcc-release/aibc_mock_decoder.so --allow exports/aibc_mock_decoder.allow
  ```

  MSVC, MinGW, and ELF each exported exactly 18 SDK symbols and one plugin symbol. A byte-level
  audit of the SDK, CLI, Worker, and Mock plugin Release binaries for all three targets passed for
  all 12 artifacts with no embedded checkout path.

- Final repository gates:

  ```powershell
  git add -N .
  git diff --check HEAD
  python tools/check_policy.py --root .
  clang-format --dry-run --Werror <all Git-listed C/C++ sources>
  npm run typecheck
  npm run lint
  npm test
  npm run format:check
  git diff --stat HEAD
  git diff --name-status HEAD
  git status --short
  ```

  Diff whitespace, repository policy, native formatting, 16 JSON files, and two YAML workflows all
  passed. The reviewed diff contains 80 task-scope files, 10,299 insertions, and 184 deletions;
  the deletions are the replacement of the two pre-existing MCP decode schema drafts. No original
  governing specification was modified.

### Problems found and resolved during validation

- Linux initially closed the verified `/proc/self/fd/N` plugin descriptor immediately after
  `dlopen`. Descriptor-number reuse could alias a different plugin to an earlier loader name. The
  host now retains the read-only descriptor until module unload; the thread/lifecycle conformance
  test exposed the defect and the 100-run stress check verifies the correction.
- Concurrent MSVC Debug/Release lifecycle tests originally shared a fixed temporary log. The test
  now uses a PID-specific name and removes it after use.
- The WSL system `jsonschema` was too old for Draft 2020-12, producing an expected 11/12 trial run.
  Final runs used the pinned build-local test requirements and passed 12/12.
- This Chinese Windows host's MSVC+Ninja `/showIncludes` prefix is encoded differently in Ninja's
  dependency metadata, so one incremental trial retained a stale object after a private class
  layout change. Clean Debug/Release rebuilds corrected the local artifact and passed 12/12. The
  checked-in Windows CI uses the Visual Studio generator rather than this local Ninja path.

### Limits and next safe task

- No barcode detector, sampler, parser, checksum, ECC, or decoder exists. The only accepted file is
  the owned bounded Gray8 fixture, and the Mock plugin always returns `NO_SYMBOL`.
- Native core has no image decoder, network stack, Node dependency, automatic plugin discovery,
  signing trust chain, or process crash isolation. Only explicit absolute plugin paths are loaded.
- M0 native decode accepts only `timeout_ms == 0`; cancellation is a preflight token check. The MCP
  supervisor enforces its external Worker deadline. Full in-flight cooperative cancellation and
  production plugin isolation remain deferred.
- Remote GitHub Actions, Linux Clang, and the Clang/libFuzzer smoke job were not executed locally.
  They are configured but cannot be claimed as run because this task intentionally did not push.
- GCC 11 sanitizer binaries retain compiler-generated source-location metadata despite prefix-map
  flags. Release MSVC, MinGW, and ELF artifacts passed the path audit; sanitizer outputs are
  non-distributable test artifacts.
- No implementation commit, push, PR, publication, or release was made. The next safe task is M1
  image foundations only: plane/ROI/orientation contracts, workspace, trace controls, and a broader
  fuzz corpus, still without entering barcode algorithms.
