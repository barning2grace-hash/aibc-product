# M2.0 Owner Test Guide

## What this handoff contains

This is the M2.0 **plugin-package readiness** stage. It adds a strict manifest contract, an exact
manifest/binary integrity checker, comprehensive negative tests, and a blocked Han Xin SDK contract
audit. It does not contain a Han Xin decoder, vendor SDK, vendor binary, image-file decoder, plugin
discovery, or runtime authorization change.

The expected result of this stage is:

- the existing SDK, CLI, Worker, Mock plugin, MCP adapter, ABI, and exports continue to pass;
- the package checker accepts a valid manifest bound to the exact built Mock plugin bytes;
- the checker rejects tampering, ambiguous JSON, path links, wrong targets, and wrong expectations;
- successful output says `integrity_verified` and `provided_untrusted`; and
- `docs/hanxin/SDK_CONTRACT_AUDIT.md` remains `BLOCKED`.

## Test prerequisites

Use Python 3 with the repository-pinned test dependencies before configuring:

```text
python -m pip install -r tools/requirements-test.txt
```

Use Node.js 22 and the locked npm graph only for the optional MCP regression below. No Node package
is required by the native SDK or the new package checker.

For single-configuration generators such as Ninja, keep `CMAKE_BUILD_TYPE=Release` explicit. An
empty build type creates `NOCONFIG` install metadata and cannot satisfy the Release consumer check.

## Linux or WSL test

From the extracted source root:

```text
cmake -S . -B build/owner -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/owner --parallel
ctest --test-dir build/owner --output-on-failure --no-tests=error
cmake --build build/owner --target check-exports
```

To run only the new large-stage suite:

```text
ctest --test-dir build/owner -R unit_plugin_package_checker --output-on-failure
```

## Windows test

Use a Developer Command Prompt with CMake, Ninja, Python, and the selected compiler available:

```text
cmake -S . -B build\owner -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build\owner --parallel
ctest --test-dir build\owner --output-on-failure --no-tests=error
cmake --build build\owner --target check-exports
```

Focused suite:

```text
ctest --test-dir build\owner -R unit_plugin_package_checker --output-on-failure
```

## Acceptance checklist

Accept M2.0 when all of the following are true:

1. Configure, build, complete CTest, and `check-exports` pass.
2. `unit_plugin_package_checker` passes on the local platform.
3. Existing CLI/Worker/MCP behavior is unchanged.
4. No new public C symbol or plugin-table field appears.
5. No plugin package is trusted merely because the checker passes.
6. No claim is made that Han Xin decoding is implemented or tested.

## Next owner-supplied boundary

Actual Han Xin adapter work starts only after the owner supplies an authorized private intake that
meets `docs/hanxin/SDK_CONTRACT_AUDIT.md`. At minimum it must establish the exact headers and
libraries per target, calling convention, ownership and release rules, threading/global-state
behavior, input stride/format rules, raw-byte/text/geometry semantics, timeout/cancellation/crash
behavior, version/error APIs, redistribution terms, and an owned conformance corpus. Missing facts
remain blockers rather than guessed defaults.

## Optional MCP regression

M2.0 does not modify MCP code, but the existing adapter can be rechecked with the lockfile:

```text
cd services/aibc-mcp
npm ci --ignore-scripts
npm run typecheck
npm run lint
npm test
npm run format:check
```
