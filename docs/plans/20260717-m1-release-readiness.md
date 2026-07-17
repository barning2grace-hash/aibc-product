# M1.7 Release Readiness Evidence Execution Plan

## Goal

Close the locally actionable release-evidence gaps left by the M1.6 checkpoint
`d363b55c2da4ca49a01d733ade47a4ace29930fc`: reproduce the checked-in Linux Clang,
Clang ASan+UBSan, Clang fuzz-smoke, and clang-format 18 gates without mutating the host system,
then audit the complete release workflow and record the exact evidence that is still unavailable
without a remote push.

This task may establish local engineering readiness. It does not authorize a public release.

## Non-goals

- No product version or ABI change, release tag, branch change, remote push, PR, package, signing,
  SBOM publication, deployment, or artifact publication.
- No barcode detection or decoding algorithm, image-file decoder, network capability, plugin,
  protocol/schema extension, public export, or production dependency.
- No weakening of warnings, sanitizers, fuzzing, compatibility tests, policy checks, or schemas.
- No system-wide package installation or modification of WSL/Windows toolchain configuration.
- No claim that GitHub Actions ran remotely.

## Inputs and authority

- M1 requirements `M1-001` through `M1-008` and the completed M1.6 Outcome.
- `AGENTS.md`, `PLANS.md`, `docs/ARCHITECTURE.md`, `docs/ABI_AND_PLUGIN.md`,
  `docs/SECURITY.md`, and `docs/QUALITY_GATES.md`.
- `.github/workflows/native.yml` and `.github/workflows/policy-mcp.yml` are the CI command authority.
- Compatibility anchor: M0 `19cb05625059d25d66cedc210f8b789cb27e4bdc`.
- Starting checkpoint: M1.6 `d363b55c2da4ca49a01d733ade47a4ace29930fc`.

## Constraints

- Preserve the clean-room boundary and all M0/M1 public, plugin, Worker, CLI, and MCP contracts.
- Use only an official, checksum-verified Clang/LLVM binary distribution extracted beneath ignored
  `build/toolchain`; do not add it, its archive, caches, or generated build trees to Git.
- Match CI intent with Clang 18, Ninja, warnings as errors, ASan+UBSan, and the checked-in fuzz
  corpora. Keep the repository-local Python test dependency path explicit.
- Machine-facing stdout remains protocol-only; release auditing must not introduce runtime logs.
- Any compiler-exposed source correction must be minimal, tied to a concrete diagnostic, covered
  by existing or strengthened tests, and followed by the complete affected validation matrix.

## Proposed design

1. Verify the repository checkpoint, CodeGraph state, workflows, host/WSL environment, and existing
   local build evidence.
2. Resolve the official Clang 18 release archive and published SHA-256 from authoritative release
   metadata. Download once into `build/toolchain`, verify the checksum before extraction, and use
   absolute compiler/tool paths without installing packages.
3. Configure clean Ninja builds for Linux Clang Debug, Release, and ASan+UBSan. Run the complete
   CTest suite for each configuration with the repository-local Python schema dependency.
4. Configure the Clang sanitizer/libFuzzer target and run all three checked-in corpora for 100
   iterations each. Run clang-format 18 in dry-run/Werror mode over every tracked native source.
5. Re-run policy, secret-policy tests, ABI/export audits through CTest, schema/MCP gates when any
   relevant source changes, workflow pin/permission/no-release inspection, and complete diff audit.
6. Record exact commands, results, deviations, remaining remote-CI boundary, and rollback evidence
   in this plan. Create at most one local evidence checkpoint; do not push, tag, or publish it.

## File-level plan

- `docs/plans/20260717-m1-release-readiness.md`: record scope, verified tool provenance, commands,
  results, failures, and remaining blockers.
- Production/build/test files: remain unchanged unless Clang 18 exposes a concrete portability or
  correctness defect. If so, change only the minimum directly affected files and tests.
- `build/toolchain` and new Clang build directories: local ignored evidence only, never committed.

## Tests and evidence

- Clang 18 Debug and Release clean builds plus complete CTest.
- Clang 18 ASan+UBSan clean build plus complete CTest with leak and halt-on-error settings.
- Clang 18 libFuzzer smoke for Worker JSON, Gray8 fixture, and image foundations corpora.
- `clang-format-18 --dry-run --Werror` over every tracked C/C++ source/header.
- Existing M0 C/C++ client, old/current Host/plugin, ABI manifest, export allowlist, Worker/MCP,
  schema, policy, and secret matcher gates remain green.
- Full `d363b55..HEAD` and `19cb056..HEAD` diff checks; `.codegraph/` and all build evidence remain
  untracked/ignored.

## Risks and mitigations

- A downloaded binary could be substituted. Accept only an official release URL and independently
  published SHA-256, verify before extraction, and record both provenance and observed digest.
- Ubuntu 22.04 WSL differs from the Ubuntu 24.04 runner. Use a portable official archive and report
  the OS difference; local success supplements but does not replace remote CI.
- Clang may reveal a real portability defect. Keep any fix narrow and rerun all affected native,
  sanitizer, protocol, export, and policy gates before checkpointing.
- Tool archives or generated output could pollute Git. Keep them under ignored `build/`, verify the
  staged file list explicitly, and retain `.codegraph/` as untracked local state.
- Rollback is a normal revert of the single evidence checkpoint; `d363b55` remains the M1.6 anchor.

## Milestones

- [x] Freeze release-evidence scope and non-release boundary.
- [x] Verify and prepare a local checksum-pinned Clang 18 toolchain under ignored build state.
- [x] Pass Clang Debug, Release, ASan+UBSan, fuzz-smoke, and clang-format 18 gates.
- [x] Re-run affected compatibility, export, schema/MCP, policy, and workflow audits.
- [x] Review the complete diff and record the Outcome and remaining remote-CI boundary.
- [x] Create at most one local evidence checkpoint; do not push, tag, publish, or release.

## Outcome

M1.7 completed the locally actionable release-readiness evidence without changing the product
version, ABI, public headers, schemas, package dependencies, or runtime protocol behavior. The
single local checkpoint containing this plan and the narrow portability/test corrections is the
handoff boundary; its hash is reported after commit creation. Nothing was pushed, tagged,
published, packaged, signed, or deployed.

### Tool provenance

- WSL distro: Ubuntu 22.04 (`Ubuntu-22.04-RK`); the checked-in GitHub runner remains Ubuntu 24.04.
- CMake 3.31.8 and repository-local Python dependencies reused from ignored M1 build state.
- Official LLVM 18.1.8 Ubuntu archive, observed and published SHA-256
  `54ec30358afcc9fb8aa74307db3046f5187f9fb89fb37064cdde906e062ebf36`.
- Ubuntu `libtinfo5_6.3-2ubuntu0.2_amd64.deb`, locally extracted rather than installed, observed and
  published SHA-256 `b9bb64e716a7d9de05b1b33992763142ca81bcae3a7f8ce7e29fa3c6fd32f1e8`.
- Ninja 1.12.1 Linux archive, observed and published SHA-256
  `6f98805688d19672bd699fbbfa2c2cf0fc054ac3df1f0e6a47664d963d530255`.
- `clang++` and `clang-format` both reported 18.1.8; GCC reported 11.4.0; Node reported 22.23.1.
- All archives, extracted runtimes, build trees, and generated fuzz corpora are beneath ignored
  `build/`. `.codegraph/` remains separate untracked local state and was not staged.

### Compiler-exposed corrections

- Clang `-Werror` diagnosed the lifecycle sentinel as unused in one compile-time test-plugin
  variant. Marked that test-only atomic `[[maybe_unused]]`; no behavior changed.
- Clang sanitizer-instrumented ELF DSOs intentionally retain sanitizer runtime references for the
  instrumented executable to resolve. `--no-undefined` is now omitted only for Clang ASan/UBSan
  builds; the ELF version script remains active. Clang non-sanitized and GCC sanitizer link files
  each retain three `--no-undefined` uses.
- Clang UBSan C11 compatibility executables needed the C++ UBSan vptr runtime pulled by the
  instrumented C++ SDK. Their sources still compile as C11; only these two Clang+UBSan final links
  use the C++ driver. Normal Debug and Release continue to link through the C driver.
- The M0 compatibility plugin could expose compiler/runtime implementation symbols in Debug and
  sanitizer configurations. Its test target now uses the same exact plugin `.def`/ELF version
  script as the current mock plugin, so every configuration exports only `aibc_plugin_query`.
- Clang-format 18 requires a space between `stat` declarations and `{}` where the previously used
  local clang-format 19 did not. The five affected declarations were changed formatting-only; the
  CI-authoritative clang-format 18 gate passes across all 55 tracked native files.

### Accepted validation evidence

The final native matrix used clean builds and complete CTest runs:

- MSVC Debug and Release: 25/25 each.
- MinGW GCC Debug and Release: 25/25 each.
- WSL GCC Release and ASan+UBSan: 25/25 each.
- WSL Clang 18 Debug, Release, and ASan+UBSan: 25/25 each.
- Aggregate: 225/225 CTest executions passed. The sanitizer suites used leak detection,
  strict-string checks, stack traces, and halt-on-error; no sanitizer finding occurred.

Final Windows commands, with the configured build directories as the reproducibility boundary:

```text
cmd.exe /d /s /c 'call C:\PROGRA~1\MICROS~4\2022\COMMUN~1\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64 && cmake --build build\msvc-debug --clean-first --parallel && cmake --build build\msvc-release --clean-first --parallel'
cmake --build build\mingw-debug --clean-first --parallel
cmake --build build\mingw-release --clean-first --parallel
ctest --test-dir build\msvc-debug --output-on-failure --no-tests=error --timeout 120
ctest --test-dir build\msvc-release --output-on-failure --no-tests=error --timeout 120
ctest --test-dir build\mingw-debug --output-on-failure --no-tests=error --timeout 120
ctest --test-dir build\mingw-release --output-on-failure --no-tests=error --timeout 120
```

Final WSL commands were passed to `wsl.exe --distribution Ubuntu-22.04-RK -- bash -lc` after
changing to `/mnt/d/work/aibc_codex_bootstrap/product`:

```text
export PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake \
  --build build/wsl-gcc-release --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake \
  --build build/wsl-gcc-sanitized --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest \
  --test-dir build/wsl-gcc-release --output-on-failure --no-tests=error --timeout 120
ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1:halt_on_error=1 \
  UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest \
  --test-dir build/wsl-gcc-sanitized --output-on-failure --no-tests=error --timeout 120
export LD_LIBRARY_PATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/clang18-runtime/root/lib/x86_64-linux-gnu:/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/clang18-runtime/root/usr/lib/x86_64-linux-gnu
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake \
  --build build/wsl-clang-debug --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake \
  --build build/wsl-clang-release --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake \
  --build build/wsl-clang-sanitized --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake \
  --build build/wsl-clang-fuzz --clean-first --parallel
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest \
  --test-dir build/wsl-clang-debug --output-on-failure --no-tests=error --timeout 120
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest \
  --test-dir build/wsl-clang-release --output-on-failure --no-tests=error --timeout 120
ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1:check_initialization_order=1:halt_on_error=1 \
  UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest \
  --test-dir build/wsl-clang-sanitized --output-on-failure --no-tests=error --timeout 120
```

The clean `build/wsl-clang-fuzz` target built 27/27 steps. The three libFuzzer executables then ran
100 iterations each against isolated copies of the checked-in corpora (verified initial seed counts
5/1/1):

```text
export ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1:check_initialization_order=1:halt_on_error=1
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
./build/wsl-clang-fuzz/fuzz_worker_json -runs=100 build/fuzz-corpus-final-20260717-seeded/worker
./build/wsl-clang-fuzz/fuzz_gray8_fixture -runs=100 build/fuzz-corpus-final-20260717-seeded/gray8
./build/wsl-clang-fuzz/fuzz_image_foundations -runs=100 build/fuzz-corpus-final-20260717-seeded/image_foundations
```

All three completed without ASan/UBSan findings. An earlier discarded isolated invocation used an
empty corpus because PowerShell `-LiteralPath` did not expand the copy wildcard; it also completed,
but it was not counted as evidence and was replaced by the verified seeded run above. No untracked
file remains beneath the checked-in `fuzz/corpus` tree.

Additional accepted gates:

- `clang-format 18.1.8 --dry-run --Werror`: 55/55 tracked C/C++ sources and headers.
- `python tools/check_policy.py --root .`: passed.
- `python tools/test_check_policy.py --policy tools/check_policy.py`: passed.
- MCP `typecheck`, `lint`, `build`, `npm test`, and `format:check`: passed; tests 43/43.
- Standalone SDK/mock-plugin export audit passed for MSVC, MinGW, Clang ELF, and GCC ELF:
  20 SDK symbols and exactly one plugin symbol on every audited binary. CTest also passed the M0
  compatibility-plugin export audit.
- `git diff --exit-code d363b55 -- include exports schemas services/aibc-mcp/package*.json`:
  no public-contract or dependency change.
- Workflow review found read-only permissions, timeouts, full-SHA action pins, disabled checkout
  credential persistence, and no publish/release/upload action.
- `git diff --check` passed; ignored tool/build evidence and untracked `.codegraph/` were excluded
  from the checkpoint.

Exact standalone format, policy, and export commands were:

```text
git ls-files -z '*.h' '*.hpp' '*.c' '*.cc' '*.cpp' | xargs -0 ./build/toolchain/clang+llvm-18.1.8-x86_64-linux-gnu-ubuntu-18.04/bin/clang-format --dry-run --Werror
python tools/check_policy.py --root .
python tools/test_check_policy.py --policy tools/check_policy.py
python tools/check_exports.py --library build/msvc-debug/aibc.dll --allow exports/aibc.allow
python tools/check_exports.py --library build/msvc-debug/aibc_mock_decoder.dll --allow exports/aibc_mock_decoder.allow
python tools/check_exports.py --library build/mingw-debug/aibc.dll --allow exports/aibc.allow
python tools/check_exports.py --library build/mingw-debug/aibc_mock_decoder.dll --allow exports/aibc_mock_decoder.allow
python3 tools/check_exports.py --library build/wsl-clang-release/libaibc.so.0.1.0 --allow exports/aibc.allow
python3 tools/check_exports.py --library build/wsl-clang-release/aibc_mock_decoder.so --allow exports/aibc_mock_decoder.allow
python3 tools/check_exports.py --library build/wsl-gcc-release/libaibc.so.0.1.0 --allow exports/aibc.allow
python3 tools/check_exports.py --library build/wsl-gcc-release/aibc_mock_decoder.so --allow exports/aibc_mock_decoder.allow
```

The MCP commands ran from `services/aibc-mcp` exactly as follows:

```text
node --version
npm run typecheck
npm run lint
npm run build
npm test
npm run format:check
```

### Deviations and remaining boundary

Discarded command-setup attempts included the wrong local WSL distro alias, a cross-shell variable
expansion error, the empty-corpus copy described above, and a nonexistent shorthand plugin
allowlist path. Each was corrected without changing tracked source, and only the successful reruns
above are accepted as evidence.

Remote GitHub Actions were not and cannot be executed without pushing. Local Ubuntu 22.04 Clang 18
evidence therefore supplements but does not replace the configured Ubuntu 24.04 GCC/Clang matrix.
No release mutation is authorized by this outcome. The next safe task is a separate release-candidate
dry run or remote-CI review with explicit authorization; it must retain the no-push/no-publish
boundary unless that authority is separately granted.
