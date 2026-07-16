# AIBC M0 SDK Skeleton

This repository contains the M0 engineering foundation for a clean-room barcode SDK. It deliberately contains no barcode detection or decoding algorithm.

## Native build

```text
cmake -S . -B build/native -G Ninja -DBUILD_TESTING=ON
cmake --build build/native --parallel
ctest --test-dir build/native --output-on-failure --no-tests=error
cmake --build build/native --target check-exports
```

The public C header is C11-compatible, the convenience wrapper requires C++17, and implementation targets use C++20.

## M0 commands

```text
aibc capabilities --json
aibc decode --input <fixture.aibcgray8> --json
aibc self-test --json
```

The owned fixture and JSONL worker contracts are documented in `docs/M0_CONTRACTS.md`. Machine-facing stdout is protocol-only.

## MCP

The TypeScript stdio adapter is isolated in `services/aibc-mcp` and requires an explicit absolute worker path. File decode additionally requires at least one absolute configured root intersecting the MCP client's current roots.
