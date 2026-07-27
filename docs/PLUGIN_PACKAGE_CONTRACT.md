# Decoder Plugin Package Integrity Contract

## 1. Purpose

A decoder plugin package contains one native plugin binary and one sidecar manifest. The package
checker binds the manifest to the exact binary bytes before a reviewed deployment or future loader
integration.

This contract is intentionally narrower than plugin trust. A successful check proves:

- the manifest is strict version 1.0 JSON with no duplicate or unknown keys;
- the selected binary is a bounded regular file reached without a symbolic link or reparse point;
- the binary basename, byte size, and SHA-256 match the manifest; and
- optional bounded caller expectations for plugin ID, symbology, operating system, and
  architecture match.

A successful check does **not** prove:

- that the binary exports the declared entry symbol;
- that runtime capabilities, thread behavior, limits, geometry, or metadata are truthful;
- that the code is safe, signed, licensed, redistributable, or derived from an authorized source;
- that the binary was built reproducibly; or
- that the same bytes will later be loaded.

The result therefore always uses `"claims_trust":"provided_untrusted"` and
`"status":"integrity_verified"`. No result uses `trusted`, `approved`, or `release_ready`.

## 2. Files and schemas

- Package manifest: `schemas/plugin/decoder-plugin-package.v1.schema.json`
- Check result: `schemas/plugin/decoder-plugin-package-check-result.v1.schema.json`
- Checker: `tools/check_plugin_package.py`
- Tests: `tools/test_check_plugin_package.py`

The schema and checker are additive source-tree tooling. The runtime still loads only explicit
plugin paths supplied through `aibc_v1_runtime_options`; there is no plugin discovery and no
manifest-based authorization in M2.0.

## 3. Manifest model

One manifest describes exactly one plugin binary.

### Plugin identity

- lowercase bounded plugin ID;
- semantic version;
- bounded build fingerprint;
- fixed plugin ABI `65536` (`0x00010000`); and
- fixed entry symbol `aibc_plugin_query`.

### Binary identity

- basename only, with no directory separator or traversal component;
- exact byte size and lowercase SHA-256;
- target operating system and architecture; and
- PE for Windows or ELF for Linux/Android.

The checker does not parse PE or ELF. The format field remains an untrusted package claim until a
separate binary audit validates it.

### Runtime claims

- declared thread model and isolation recommendation;
- maximum width, height, payload bytes, symbol count, and timeout; and
- process-isolated plugins paired only with `process_required`.

These fields are bounded declarations, not observed runtime evidence.

### Capability claims

- pixel formats and symbologies;
- orientation metadata support;
- raw bytes marked authoritative;
- optional labelled text behavior; and
- geometry and validation-metadata fidelity.

A future adapter conformance suite must compare these claims with the runtime capability table and
observed behavior.

### Provenance and redistribution claims

- first-party or authorized-vendor source type;
- SDK identity, version, and build fingerprint;
- license identifier;
- redistribution state;
- evidence reference; and
- SBOM component identity.

The checker preserves only a bounded subset in its result and labels every claim untrusted. License
approval requires human review of the actual governing terms.

## 4. Checker usage

```text
python tools/check_plugin_package.py \
  --manifest <plugin-manifest.json> \
  --binary <plugin-binary> \
  --expected-plugin-id <canonical-plugin-id> \
  --expected-symbology hanxin \
  --expected-os <windows|linux|android> \
  --expected-architecture <x86_64|arm64>
```

On success, stdout contains exactly one canonical JSON line conforming to the check-result schema.
On failure, stdout is empty, stderr contains one stable error code, and the process exits with code
1. Argument-parser usage errors exit before package evaluation.

## 5. File safety and boundedness

The checker:

- limits the manifest to 1 MiB and the binary to 1 GiB;
- rejects empty files, non-regular files, linked path components, malformed UTF-8, a UTF-8 BOM,
  duplicate keys, excessive JSON depth/node count, and unsupported values;
- on Windows, rejects UNC paths, device namespaces, alternate data streams, reserved device names,
  drive-relative paths, and components with trailing dots or spaces before any file access;
- walks every POSIX path component through descriptor-relative no-follow directory opens and
  uses conservative link/reparse checks on platforms without that primitive;
- compares file identity, size, mode, and high-resolution change times before and after reading;
- rejects premature EOF or appended bytes; and
- never imports, maps, executes, or dynamically loads the plugin.

This is check-time integrity only. A future runtime integration must either retain the verified file
handle through loading or repeat the verification immediately before loading from a no-follow
handle. A path checked earlier is not durable authorization.

## 6. Han Xin package boundary

Before an authorized Han Xin adapter can be implemented:

1. `docs/hanxin/SDK_CONTRACT_AUDIT.md` must move from `BLOCKED` to `PASSED` using owner-approved
   evidence.
2. The adapter must expose only the generic plugin ABI; vendor types stay in private adapter
   implementation files.
3. One package manifest is produced per binary target.
4. The manifest/binary pair passes this checker with the expected plugin ID and `hanxin` symbology.
5. Runtime conformance, symbol export, corpus, crash, thread-model, CLI/Worker/MCP, license, and SBOM
   evidence are evaluated separately.

The core remains buildable and usable when the package is absent.
