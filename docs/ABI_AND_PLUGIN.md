# Stable ABI and Decoder Plugin Contract

## 1. Public ABI principles

- All exported C names use `aibc_v1_`.
- Opaque handles only.
- Every extensible input/output structure starts with `uint32_t struct_size`.
- Every byte/text field is pointer + explicit length.
- Text encoding is explicit; raw bytes remain authoritative.
- No `std::string`, `std::vector`, RTTI, exceptions, vendor types, OpenCV types, or compiler-owned allocators cross ABI.
- SDK allocates result sets; caller releases through matching SDK function.
- New minor versions append fields only.
- Major ABI versions get new symbol prefixes.

### 1.1 M1 image-option extension

- `AIBC_ABI_VERSION` remains `0x00010000`; the SDK export set remains the frozen 18-symbol M0 set.
- `aibc_v1_scan_options` retains its 16-byte M0 minimum prefix and appends `trace_level`,
  `reserved0`, and an inline extensible `aibc_v1_region`.
- Null or M0-sized options select the complete stored image. A present Region uses half-open stored
  coordinates and is normalized by the Host before plugin routing.
- Orientation is metadata only: the Host never rotates or copies pixels. Non-zero orientation is
  routed only to plugins that report `AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA`.
- `AIBC_TRACE_BASIC` reserves the stable numeric value for the next separately reviewed slice. It
  is rejected in M1.3a; no trace structure, ownership behavior, or export is active yet.
- Outer and nested `struct_size` values are validated at complete-field boundaries. Unknown,
  well-formed Region tails are ignored; partial or overclaimed nested regions are rejected.

### 1.2 M1 basic trace extension

- `AIBC_TRACE_BASIC` records only Host-generated numeric events for input acceptance, region
  normalization, plugin routing, each invoked plugin decode, and final status.
- Events contain a stable numeric stage, status, zero flags, and an informational monotonic
  duration. They contain no pointers, payload, pixels, paths, caller/plugin strings, hashes,
  addresses, thread IDs, or wall-clock timestamps.
- A trace contains at most 64 events. `AIBC_TRACE_NONE` performs no trace allocation or clock read.
- Trace storage is owned by ResultSet and survives Runtime, Scanner, plugin, input, and call-local
  workspace teardown. Accessors copy pointer-free event values into caller-provided structures.
- The SDK exports exactly 20 symbols after adding `aibc_v1_result_set_get_trace_count` and
  `aibc_v1_result_set_get_trace_event`. `AIBC_ABI_VERSION` and the plugin ABI remain unchanged.
- Failed decode calls retain the null-result contract; any partial internal trace is destroyed and
  cannot be observed.

Minimum public surface:
- runtime create/release;
- scanner create/release;
- capability query;
- synchronous decode;
- optional session/video API;
- result-set access/release;
- diagnostic/trace access;
- version/build information;
- cancellation token.

## 2. Plugin ABI

A plugin exports exactly one symbol:

```c
const aibc_decoder_plugin_v1*
aibc_plugin_query(uint32_t requested_abi);
```

The returned table includes:
- ABI and structure size;
- plugin ID/version/build fingerprint;
- capability query;
- create/destroy;
- configure;
- decode;
- reset;
- optional cancel;
- self-test.

## 3. Memory model

Plugins do not return ownership of their own heap objects.

Decode receives a host-owned result sink:
- `begin_symbol`;
- `set_symbology`;
- `set_raw_bytes`;
- `set_text`;
- `set_geometry`;
- `set_validation`;
- `add_warning`;
- `add_diagnostic`;
- `end_symbol`.

The sink copies into a host arena. This prevents allocator and CRT mismatches.

## 4. Thread model declaration

Each plugin declares exactly one:
- `REENTRANT`: one instance may be called concurrently.
- `INSTANCE_SERIAL`: separate instances may run concurrently; one instance is serialized.
- `GLOBAL_SERIAL`: all calls for the plugin are serialized.
- `PROCESS_ISOLATED`: calls must go through a worker process.

The host enforces the declared model.

## 5. Plugin package manifest and integrity preflight

M2.0 defines the strict sidecar manifest in
`schemas/plugin/decoder-plugin-package.v1.schema.json`. One manifest records exactly one binary:

- plugin ID, semantic plugin version, build fingerprint, fixed plugin ABI, and entry symbol;
- exact binary basename, byte size, SHA-256, operating system, architecture, and claimed format;
- supported symbologies and pixel formats;
- maximum dimensions, payload bytes, symbol count, and timeout;
- geometry, text, orientation, and validation-metadata fidelity claims;
- thread model and isolation requirement; and
- bounded SDK provenance, license, redistribution, evidence, and SBOM claims.

`tools/check_plugin_package.py` rejects malformed or ambiguous manifests, linked/non-regular files,
unstable reads, and any basename, size, digest, target, or caller-expectation mismatch. It never
loads or executes the binary. A successful result is `integrity_verified` and always labels
manifest claims `provided_untrusted`. It is not a signature, license grant, export audit, runtime
capability proof, loading authorization, or release approval.

The runtime remains explicit-path only and does not consume this manifest in M2.0. A future loader
change must retain the verified file handle through loading or revalidate immediately before loading
to avoid time-of-check/time-of-use substitution. See `docs/PLUGIN_PACKAGE_CONTRACT.md`.

## 6. Han Xin adapter acceptance checklist

Before implementation, obtain:
- complete C/C++ headers and calling convention;
- redistribution/license terms;
- supported OS/architectures;
- static vs dynamic linkage requirements;
- image formats and stride semantics;
- memory ownership and release functions;
- thread safety and global state behavior;
- callback lifetime;
- error code definitions;
- timeout/cancellation behavior;
- maximum image/payload sizes;
- raw bytes vs text behavior;
- geometry and ECC/checksum metadata;
- SDK version query;
- crash/recovery behavior.

Missing facts become explicit blockers, not guesses.

## 7. Isolation modes

### Embedded/in-process
Used for low-latency trusted deployments. Plugin crash terminates the host.

### Worker/out-of-process
Recommended for MCP and remote service:
- long-lived worker;
- bounded IPC messages;
- no inherited secrets;
- filesystem allowlist;
- memory/CPU/time quotas;
- crash restart with circuit breaker;
- input/output hashes for replay;
- no arbitrary network by default.

## 8. Export hygiene

- Windows `.def` file lists only `aibc_v1_*`.
- ELF version script exports only `aibc_v1_*`.
- Plugin exports only `aibc_plugin_query`.
- CI fails on unexpected symbols.
