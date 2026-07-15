# Codex Task 02 — Han Xin SDK Vertical Slice

Run only after M0 passes and the authorized Han Xin SDK headers, libraries, license terms and sample applications are available inside a private approved directory.

---

Read `AGENTS.md`, `PLANS.md`, `docs/ARCHITECTURE.md`, `docs/ABI_AND_PLUGIN.md`, `docs/SECURITY.md`, and the approved Han Xin SDK interface documents. Create an execution plan before coding.

Goal:
Implement the Han Xin capability as a replaceable plugin and deliver end-to-end decoding through C ABI, CLI, worker and MCP without exposing vendor types or names in public contracts.

First, perform a blocking contract audit. Write `docs/hanxin/SDK_CONTRACT_AUDIT.md` covering:
- calling convention;
- binary redistribution rights;
- supported platforms/architectures;
- static/dynamic linkage;
- image buffers, strides and ownership;
- output byte/text encoding;
- release functions;
- thread safety/global state;
- maximum inputs/outputs;
- geometry/ECC metadata;
- timeouts/cancellation;
- version query;
- error codes;
- callback lifetime;
- crash behavior.

If any ownership, calling-convention or thread-safety fact is unknown, stop with a blocking report. Do not infer it.

Implementation requirements:
1. The core must compile and pass tests when the Han Xin plugin is absent.
2. All vendor headers are confined to `plugins/hanxin/vendor_adapter/` implementation files.
3. Public and generic plugin headers contain no vendor types.
4. Map results to canonical `hanxin` symbology.
5. Preserve raw bytes as authoritative; decoded text is optional and encoding-labelled.
6. Map geometry and validation only when the SDK actually provides reliable metadata. Otherwise mark fields unavailable/coarse.
7. Declare and enforce the actual thread model.
8. Add explicit plugin version/build fingerprint to internal diagnostics and SBOM, not normal public payloads.
9. Validate every plugin output before copying into host memory.
10. Add time, output-size and symbol-count limits.
11. Add in-process mode and design the process-isolated worker path; implement process isolation now if the audit recommends or requires it.
12. Never convert SDK quality values directly into AIBC confidence without calibration.

Testing requirements:
- plugin missing;
- incompatible ABI;
- wrong architecture/load failure;
- valid clean Han Xin cases from owned/authorized corpus;
- rotation, inversion, perspective and low contrast where supported;
- malformed inputs and extreme dimensions;
- repeated create/destroy;
- concurrent calls matching declared thread model;
- worker crash/restart simulation;
- exact raw-byte comparison;
- empty, binary and non-UTF-8 payloads;
- geometry metadata truthfulness;
- CLI and MCP vertical tests;
- no vendor symbol leakage from `aibc_sdk`.

Documentation:
- capability limitations;
- platform matrix;
- packaging/licensing separation;
- failure and fallback behavior;
- conformance mapping to Specification requirement IDs.

Do not implement a native Han Xin decoder in this task. Do not access ZBar or ZXing-C++.

Completion requires exact build/test commands, audit results, residual risks and an explicit statement that the core remains usable without the plugin.
