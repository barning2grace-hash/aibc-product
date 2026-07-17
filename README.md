# AIBC SDK Engineering Foundation

This repository contains the M0 contracts and M1 image foundation for a clean-room barcode SDK.
It deliberately contains no barcode detection or decoding algorithm.

## Native build

```text
cmake -S . -B build/native -G Ninja -DBUILD_TESTING=ON
cmake --build build/native --parallel
ctest --test-dir build/native --output-on-failure --no-tests=error
cmake --build build/native --target check-exports
```

The public C header is C11-compatible, the convenience wrapper requires C++17, and implementation targets use C++20.

## Staged install dry run

The native SDK can be installed into an isolated prefix for integration and release-candidate
inspection:

```text
cmake --install build/native --prefix build/stage --config Release
```

The staged tree contains the shared C ABI library, CLI, Worker, explicitly loaded Mock Plugin,
public headers, schemas, CMake package metadata, README, and third-party notices. Installed CMake
consumers use `find_package(AIBC CONFIG REQUIRED)` and link `AIBC::aibc` for C11 or `AIBC::cpp` for
C++17. Internal C++20 targets are not exported.

This staging capability is not a redistribution grant or public release. The repository currently
has no first-party `LICENSE`; publication remains blocked until the owner supplies reviewed license
terms and the remaining release gates are completed.

The machine-readable packaging profiles and fail-closed release gates are documented in
[`docs/PACKAGING_AND_LICENSE_READINESS.md`](docs/PACKAGING_AND_LICENSE_READINESS.md). The current
policy intentionally reports `blocked`; it does not create an archive, installer, signature, SBOM,
or publication authority.

## Native commands

```text
aibc capabilities --json
aibc decode --input <fixture.aibcgray8> --json
aibc self-test --json
```

The owned fixture and JSONL worker contracts are documented in `docs/M0_CONTRACTS.md`. Machine-facing stdout is protocol-only.

## MCP

The TypeScript stdio adapter is isolated in `services/aibc-mcp` and requires an explicit absolute worker path. File decode additionally requires at least one absolute configured root intersecting the MCP client's current roots.
