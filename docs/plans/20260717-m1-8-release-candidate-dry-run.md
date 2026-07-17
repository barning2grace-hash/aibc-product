# M1.8 Release-Candidate Staged-Install Dry-Run Execution Plan

## Goal

Turn the completed M1 SDK into an auditable, relocatable staged install tree without creating or
publishing a release artifact. Prove the installed C ABI, C++17 wrapper, CLI, Worker, Mock Plugin,
schemas, CMake package metadata, runtime dependency boundary, file inventory, and same-platform
reproducibility from the M1.7 checkpoint
`c13fe919b6a8b7367be6a5cb238b48a9067294b5`.

This slice is release-candidate evidence only. It does not declare the repository publicly
releasable.

## Non-goals

- No product/ABI version bump, release archive, installer, CPack generator, SBOM publication,
  signature, provenance attestation, tag, branch change, push, PR, deployment, or publication.
- No invented first-party license or redistribution grant; a missing license is a release blocker,
  not permission to choose one.
- No barcode detector/decoder, image-file decoder, network capability, plugin auto-discovery,
  protocol extension, or new production dependency.
- No bundling of compiler runtimes until their redistribution policy and target package profile are
  separately approved.
- No claim that local staged-install equality replaces independent remote reproducible-build or CI
  evidence.

## Inputs and authority

- M1.7 checkpoint `c13fe919b6a8b7367be6a5cb238b48a9067294b5` and its completed Outcome.
- M0 compatibility anchor `19cb05625059d25d66cedc210f8b789cb27e4bdc`.
- `PLANS.md`, `docs/ARCHITECTURE.md`, `docs/ABI_AND_PLUGIN.md`, `docs/SECURITY.md`,
  `docs/QUALITY_GATES.md`, and `docs/REPO_LAYOUT.md`.
- Current CMake target graph, export allowlists, CLI/Worker schemas, MCP release manifest,
  `THIRD_PARTY_NOTICES.md`, and checked-in CI workflows.
- Requirement boundary: M1 implementation remains frozen; this task adds delivery evidence and
  install-only behavior.

## Constraints

- Public headers, `AIBC_ABI_VERSION`, SDK version 0.1.0, exported symbol sets, plugin ABI, Worker
  and MCP protocol behavior remain unchanged.
- The installed CMake package exposes only public targets; internal C++20 targets and source paths
  must not leak into consumer metadata.
- The install tree must be relocatable and contain no build-root or source-root reference.
- Runtime smoke tests must execute from the staged tree, load the Mock Plugin only by explicit
  absolute path, keep stdout protocol-clean, and require no network access.
- File manifests use relative POSIX paths and stable ordering. Regular files carry byte size and
  SHA-256; required ELF SONAME symlinks carry only a relative in-root target. Omit timestamps,
  host paths, user names, and environment data.
- Reject absolute or root-escaping symlinks, Windows reparse points, and non-regular files while
  generating release-candidate manifests.
- All generated stages, manifests, consumer builds, and reproducibility trees remain under ignored
  `build/` paths.

## Proposed design

1. Add standard GNU install directories and CMake package helpers. Install the public shared SDK,
   C++ wrapper target, CLI, Worker, Mock Plugin, public headers, schemas, README, and third-party
   notices into explicit runtime/development/mock/schema/documentation components.
2. Export relocatable `AIBCConfig.cmake`, `AIBCConfigVersion.cmake`, and `AIBCTargets.cmake` with
   only `AIBC::aibc` and `AIBC::cpp`. Add Linux install RPATHs so staged CLI/Worker binaries resolve
   the sibling SDK library without `LD_LIBRARY_PATH`.
3. Add dependency-free deterministic install-manifest generation. Fail closed on unsafe root
   entries and test stable ordering, hashes, path privacy, safe ELF links, and unsafe
   symlink/reparse rejection.
4. Add a CTest staged-install integration test. Install twice, compare manifests, configure C11 and
   C++17 consumers exclusively through `find_package(AIBC CONFIG)`, run both consumers, invoke the
   staged CLI with the staged Mock Plugin, and exercise Worker shutdown JSONL.
5. Correct the MCP release manifest to the already implemented Worker/MCP schema 1.1 contract and
   add a metadata consistency test; do not change adapter or SDK semantic versions.
6. Perform separate Windows and Linux staged-install smoke, export audit, runtime dependency
   inspection, source/build-path leak scan, same-build two-stage comparison, and independent clean
   Clang Release build/install manifest comparison.
7. Re-run the complete native matrix, MCP gates, policy, formatting, export allowlists, full diff
   review, and M0 compatibility checks. Record blockers without weakening release gates.

## File-level plan

- `CMakeLists.txt`: install/export rules, install RPATH, package config generation.
- `cmake/AIBCConfig.cmake.in`: relocatable installed package entry point.
- `tools/create_install_manifest.py`: deterministic, dependency-free staged-tree inventory.
- `tools/test_create_install_manifest.py`: positive, boundary, and unsafe-entry tests.
- `tests/package/*`: installed C11/C++17 consumer sources and CMake project.
- `tests/integration/test_install_tree.py`: staged layout, consumer, CLI, Worker, plugin, and
  two-stage manifest integration checks.
- `tests/integration/test_release_metadata.py`: version/protocol/schema release-manifest
  consistency.
- `tests/CMakeLists.txt`: register the new release-candidate evidence tests.
- `services/aibc-mcp/release-manifest.json`: reflect the already active 1.1 protocol/schema set.
- `README.md`: document staged installation and installed CMake target names.
- This plan: commands, results, deviations, blockers, and rollback evidence.

## Tests and evidence

- CMake configure/build/install on MSVC, MinGW, Linux GCC, and Linux Clang configurations.
- Installed C11 client linked with `AIBC::aibc`; installed C++17 client linked with `AIBC::cpp`.
- Staged CLI capabilities/self-test against an explicit absolute staged Mock Plugin path.
- Staged Worker protocol 1.1 shutdown request/response with stdout containing exactly one JSONL
  response line.
- Two installs from one build produce byte-identical deterministic manifests.
- Two independent Clang Release configure/build/install trees produce byte-identical manifests, or
  record the exact differing paths as a release blocker.
- Accept only relative in-root ELF symlinks; reject escaping/absolute symlinks, Windows reparse
  points, and non-regular files.
- No source/build absolute path in installed text metadata; no internal target exported.
- Platform dependency inspection; missing non-system runtimes become explicit blockers.
- Existing 25-test native suites, sanitizer/fuzz gates, 43-test MCP suite, clang-format 18, policy,
  secret matcher, ABI manifests, and export allowlists remain green.
- `git diff --check`, complete `c13fe91..HEAD` review, public ABI diff audit, staged-file review, and
  post-checkpoint status review.

## Risks and mitigations

- Install exports can accidentally expose private targets or paths. Export only public interface
  targets, scan installed CMake files, and compile consumers outside the source tree.
- Installed executables can fail to resolve the SDK. Use platform-native co-location on Windows and
  origin-relative install RPATH on ELF, then execute without loader-path overrides.
- A deterministic manifest can conceal a nondeterministic binary. Compare independent clean Clang
  builds and report exact digest differences instead of normalizing binaries after the fact.
- Compiler runtimes may be absent from the staged tree. Inspect dependencies and document the
  prerequisite/redistribution blocker; do not copy runtime DLLs opportunistically.
- The repository lacks an explicit first-party `LICENSE`. Preserve that fact as a publication
  blocker and do not infer licensing from third-party notices.
- Rollback is a normal revert of the single M1.8 local checkpoint; M1.7 remains the anchor.

## Milestones

- [x] Freeze staged-install dry-run scope and non-publication boundary.
- [x] Implement relocatable install/export metadata and deterministic manifest tooling.
- [x] Add installed-consumer, staged-runtime, and release-metadata tests.
- [x] Pass cross-platform staged installs, dependency/content audits, and reproducibility checks.
- [x] Re-run complete native/MCP/policy/export/sanitizer/fuzz gates.
- [x] Review the full diff, record Outcome and blockers, and create one local checkpoint.

## Outcome

M1.8 completed the locally actionable release-candidate staged-install dry run. The installed SDK
now exposes only `AIBC::aibc` and `AIBC::cpp`, includes the CLI, Worker, explicit Mock Plugin,
public headers, schemas, CMake package metadata, README, and third-party notices, and is exercised
entirely outside the source tree. No public header, ABI version, exported symbol allowlist, product
version, runtime protocol behavior, algorithm, production dependency, or native network capability
changed. Nothing was pushed, tagged, packaged, signed, published, released, or deployed.

### Implemented evidence

- CMake install/export metadata uses GNU install directories and a relocatable package config.
  Linux CLI and Worker use `$ORIGIN/../lib`; Windows keeps the SDK DLL beside the executables.
- The public package exports only `AIBC::aibc` and `AIBC::cpp`. External C11 and C++17 consumers
  configure with `find_package(AIBC CONFIG REQUIRED)`, build, link, and run from the staged prefix.
- The deterministic manifest records sorted relative paths, sizes, SHA-256 digests, and safe
  relative ELF symlinks. It rejects an in-tree output, unsafe root, escaping/absolute symlink,
  Windows reparse point, and non-regular entry.
- The staged CLI runs capabilities and self-test with an explicit absolute Mock Plugin path. The
  staged Worker accepts protocol 1.1 shutdown and emits exactly one JSONL response with empty
  stderr. Loader search-path overrides are removed during the smoke run.
- Installed regular files are byte-scanned for UTF-8 and UTF-16 source/build paths. Installed CMake
  metadata is also checked for private `aibc_core` leakage.
- The MCP release manifest now describes the already active Worker/schema 1.1 contract while the
  adapter and SDK versions remain 0.1.0.
- Removing the optional `LIBRARY` line from the shared Mock Plugin `.def` preserves its sole export
  while allowing the same definition file to protect the differently named M0 compatibility plugin
  without MSVC LNK4070.

### Accepted validation evidence

The final native matrix was regenerated after the last CMake metadata correction and passed:

- MSVC Ninja Debug and Release: 28/28 each.
- MinGW GCC Debug and Release: 28/28 each.
- WSL GCC Release: 28/28.
- WSL Clang 18 Debug and Release: 28/28 each.
- Visual Studio 2022 multi-config Release: 28/28.
- WSL GCC and Clang 18 ASan+UBSan: 27/27 each. The staged external-consumer test is intentionally
  excluded from instrumented builds; manifest and release-metadata tests remain enabled.
- Aggregate accepted final matrix: 278/278 CTest executions passed.

Representative Windows commands, executed from the repository root, were:

```text
cmd.exe /d /s /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -no_logo -arch=amd64 -host_arch=amd64 && cmake --build build/msvc-debug --clean-first --parallel 2 && ctest --test-dir build/msvc-debug --output-on-failure --timeout 120'
cmd.exe /d /s /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -no_logo -arch=amd64 -host_arch=amd64 && cmake --build build/msvc-release --clean-first --parallel 2 && ctest --test-dir build/msvc-release --output-on-failure --timeout 120'
cmake --build build/mingw-debug --clean-first --parallel 2
ctest --test-dir build/mingw-debug --output-on-failure --timeout 120
cmake --build build/mingw-release --clean-first --parallel 2
ctest --test-dir build/mingw-release --output-on-failure --timeout 120
cmd.exe /d /s /c 'call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -no_logo -arch=amd64 -host_arch=amd64 && cmake --build build/review-msvc --config Release --clean-first --parallel 2 && ctest --test-dir build/review-msvc -C Release --output-on-failure --timeout 120'
```

Linux builds used the checked local CMake 3.31.8, Clang/clang-format 18.1.8, Ninja 1.12.1,
repository-local Python packages, and locally extracted `libtinfo5`. The effective commands were:

```text
export PYTHONPATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/wsl-python
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-gcc-release --clean-first --parallel 2
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-release --output-on-failure --timeout 120
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-gcc-sanitized --output-on-failure --timeout 120
export LD_LIBRARY_PATH=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/clang18-runtime/root/lib/x86_64-linux-gnu
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-clang-debug --clean-first --parallel 2
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-clang-debug --output-on-failure --timeout 120
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/wsl-clang-release --clean-first --parallel 2
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-clang-release --output-on-failure --timeout 120
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./build/toolchain/cmake-3.31.8-linux-x86_64/bin/ctest --test-dir build/wsl-clang-sanitized --output-on-failure --timeout 120
```

Two independent Clang 18 Release trees were configured with `BUILD_TESTING=OFF`, warnings as
errors, and `SOURCE_DATE_EPOCH=1784246400`, then built and installed into separate prefixes:

```text
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake -S . -B build/m1-8-repro-final3-clang-a -G Ninja -DCMAKE_MAKE_PROGRAM=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/ninja-1.12.1/ninja -DCMAKE_C_COMPILER=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/clang+llvm-18.1.8-x86_64-linux-gnu-ubuntu-18.04/bin/clang -DCMAKE_CXX_COMPILER=/mnt/d/work/aibc_codex_bootstrap/product/build/toolchain/clang+llvm-18.1.8-x86_64-linux-gnu-ubuntu-18.04/bin/clang++ -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DAIBC_WARNINGS_AS_ERRORS=ON
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --build build/m1-8-repro-final3-clang-a --parallel 2
./build/toolchain/cmake-3.31.8-linux-x86_64/bin/cmake --install build/m1-8-repro-final3-clang-a --prefix /mnt/d/work/aibc_codex_bootstrap/product/build/m1-8-repro-final3-stage-a
python3 tools/create_install_manifest.py --root build/m1-8-repro-final3-stage-a --output build/m1-8-repro-final3-a.json --product-version 0.1.0
```

The same commands with suffix `b` produced a byte-identical manifest. Both manifest files have
SHA-256 `0e90dbd5e802cf932d1f8e5239b6b86cedd2faee465a3f33025a28666334f4a0`.
Same-build double installs also produced identical pairs on MSVC, MinGW, GCC, and Clang. Installed
C11/C++17 consumers, CLI, Worker, and Mock Plugin smoke tests passed on every non-sanitized
configuration.

The Clang fuzz build completed, and isolated copies of the checked-in Gray8, image-foundation, and
Worker corpora each completed 100 runs without ASan/UBSan finding:

```text
./build/wsl-clang-fuzz/fuzz_gray8_fixture -runs=100 build/m1-8-fuzz-final-20260717/corpus/gray8 -artifact_prefix=build/m1-8-fuzz-final-20260717/artifacts/gray8/
./build/wsl-clang-fuzz/fuzz_image_foundations -runs=100 build/m1-8-fuzz-final-20260717/corpus/image_foundations -artifact_prefix=build/m1-8-fuzz-final-20260717/artifacts/image_foundations/
./build/wsl-clang-fuzz/fuzz_worker_json -runs=100 build/m1-8-fuzz-final-20260717/corpus/worker -artifact_prefix=build/m1-8-fuzz-final-20260717/artifacts/worker/
```

Additional final gates:

- clang-format 18.1.8 dry-run/Werror passed for the new C11/C++17 consumer sources; the complete
  tracked native formatting baseline remains unchanged.
- `python tools/check_policy.py --root .`,
  `python tools/test_check_policy.py --policy tools/check_policy.py`, manifest-tool unit tests,
  release-metadata checks, and `git diff --check HEAD` passed.
- MCP Node 22.23.1 `typecheck`, `lint`, `format:check`, `build`, and `npm test` passed; 43/43 tests.
- Explicit `tools/check_exports.py` audits passed for MSVC, MinGW, GCC ELF, and Clang ELF. Every SDK
  exposes exactly 20 allowed `aibc_v1_*` symbols and every Mock Plugin exposes only
  `aibc_plugin_query`. CTest also protects the M0 compatibility plugin export set.
- `dumpbin /dependents`, MinGW `objdump -p`, and ELF `readelf -d` dependency audits completed.
  ELF CLI/Worker RUNPATH is exactly `$ORIGIN/../lib` and staged execution succeeds with loader-path
  overrides removed.
- `git diff HEAD -- include exports/aibc.allow exports/aibc_mock_decoder.allow` is empty. The only
  export-definition edit removes the Mock Plugin `.def` library-name directive; the symbol set is
  unchanged.

### Deviations and corrected failures

- Initial Linux CTest runs used the distro's older `jsonschema`, so two schema tests failed with a
  missing `Draft202012Validator`. Re-running the complete suites with the checked repository-local
  `PYTHONPATH` passed 28/28; no test or production code was weakened.
- Initial MSVC staged-consumer attempts lacked the developer environment and later exposed
  case-duplicate `Path`/`PATH` handling; the test now derives a VsDevCmd environment without
  logging it and normalizes the runtime PATH. Debug and Release staged tests pass.
- Visual Studio multi-config initially received an empty `--build-type`; the CMake test arguments
  now append it only for single-config generators. Release passes 28/28.
- Using the named Mock Plugin `.def` for the differently named M0 plugin produced LNK4070. Removing
  only the optional `LIBRARY` directive eliminates the warning while both plugins retain their
  exact one-symbol allowlist.
- An initial clang-format invocation omitted the locally extracted `libtinfo5` path, and an initial
  policy-test invocation used the wrong option name. Both setup errors were corrected and the exact
  gates passed.
- Early reproducibility commands were rejected by PowerShell native-argument parsing, and invoking
  the Linux manifest from Windows correctly rejected ELF symlinks as Windows reparse points. The
  accepted evidence uses argument arrays and runs the manifest under Linux; the final independent
  pair is byte-identical.
- The fuzz build has `BUILD_TESTING=OFF`, so CTest correctly reported no registered tests there.
  The three explicitly required libFuzzer executables were run directly against verified seeded
  corpus copies and are the accepted fuzz evidence.

### Remaining release blockers and safe next task

- The repository still has no reviewed first-party `LICENSE`. Public distribution is blocked; no
  license or redistribution grant was inferred or invented.
- The MinGW stage does not bundle `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, or
  `libwinpthread-1.dll`. A separately approved packaging profile must decide and document their
  redistribution.
- MSVC stages depend on the supported MSVC/UCRT runtime set. A later packaging profile must declare
  the Visual C++ Redistributable prerequisite or approve compliant bundling.
- No SBOM, release archive, signature, provenance attestation, remote GitHub Actions result, or
  independent-host reproducible-build evidence exists. Local Ubuntu 22.04 WSL evidence does not
  replace the configured Ubuntu 24.04 remote matrix.
- The next safe task is a separate packaging-policy and license-readiness plan. It may define
  target-specific runtime prerequisites, SBOM inputs, artifact contents, and release checks, but
  must not publish, tag, sign, or invent license terms without separate authority.
