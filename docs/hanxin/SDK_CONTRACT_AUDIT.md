# Han Xin SDK Contract Audit

## Audit state

- Status: **BLOCKED**
- Audit date: 2026-07-27
- Repository source: draft PR #1 snapshot `ce4cce3dbc0478786a1932f7fa711f6ab022d7a9`
- Adapter implementation authorized: **NO**
- Reason: no owner-approved SDK headers, libraries, governing license terms, interface manual,
  sample application, binary checksums, or conformance corpus were present in the supplied source
  package.

This file is the required blocking report. It records unknowns rather than inferring vendor
behavior. No Han Xin detector or decoder is implemented by M2.0.

## 1. Required private intake inventory

The owner must provide the following in an approved private location outside the public source
repository. Proprietary binaries, headers, manuals, samples, keys, and license text must not be
committed here.

| Intake item | Required evidence | Current state |
| --- | --- | --- |
| SDK identity | Product name, vendor, exact version and build fingerprint | NOT_EVALUATED |
| Headers | Complete public SDK headers for each target | NOT_EVALUATED |
| Libraries | Exact static/dynamic binaries for each OS/architecture | NOT_EVALUATED |
| Checksums | Owner-recorded SHA-256 for every supplied file | NOT_EVALUATED |
| Interface manual | Calling, lifetime, errors, limits, metadata and threading contract | NOT_EVALUATED |
| Samples | Vendor-provided buildable sample showing supported image/result flow | NOT_EVALUATED |
| License terms | Governing development, deployment and redistribution terms | NOT_EVALUATED |
| Platform matrix | Supported OS, architecture, compiler/runtime and deployment model | NOT_EVALUATED |
| Corpus authority | Owned or explicitly authorized Han Xin test images and expected raw bytes | NOT_EVALUATED |
| Support statement | Vendor contact or approved authority for unresolved contract questions | NOT_EVALUATED |

A directory name, screenshot, verbal statement, copied binary, or caller-supplied hash alone is not
sufficient evidence.

## 2. Interface contract matrix

Every row is mandatory. `UNKNOWN` is a hard stop for ownership, calling convention, release,
threading, callback lifetime, and binary-redistribution facts.

| Contract fact | Evidence required | Acceptance rule | State |
| --- | --- | --- | --- |
| Calling convention | Header declaration plus platform manual | Exact convention known for every exported callback/function | NOT_EVALUATED |
| Symbol/export model | Headers and binary export listing | Required entry points and decoration documented | NOT_EVALUATED |
| Static/dynamic linkage | License/manual and supplied artifacts | Link mode and runtime dependencies explicit per target | NOT_EVALUATED |
| Input image formats | Function contract and sample | Supported planes, bit depth, channel order and alignment explicit | NOT_EVALUATED |
| Width/height limits | Manual or vendor statement | Exact inclusive limits and error behavior explicit | NOT_EVALUATED |
| Row stride semantics | Function contract and sample | Units, minimum, padding and negative-stride behavior explicit | NOT_EVALUATED |
| Input ownership | Lifetime contract | Whether the SDK copies or borrows and for how long is explicit | NOT_EVALUATED |
| Output ownership | Result type contract | Allocator owner, lifetime, mutation and release path explicit | NOT_EVALUATED |
| Release functions | Header/manual | Every allocated result has an exact matching release function | NOT_EVALUATED |
| Raw payload bytes | Result contract and corpus | Byte pointer/length, binary payloads and empty payload behavior explicit | NOT_EVALUATED |
| Text output/encoding | Result contract | Encoding label, invalid sequence behavior and optionality explicit | NOT_EVALUATED |
| Symbol count/output limits | Manual or vendor statement | Maximum symbols, bytes and truncation/error behavior explicit | NOT_EVALUATED |
| Geometry metadata | Result contract and samples | Coordinate system, point order and fidelity explicit | NOT_EVALUATED |
| ECC/check metadata | Result contract | Meaning and reliability of every reported field explicit | NOT_EVALUATED |
| Quality/confidence values | Calibration documentation | Semantics known; no direct AIBC confidence mapping without calibration | NOT_EVALUATED |
| Error codes | Header/manual | Complete values, categories, retryability and string lifetime explicit | NOT_EVALUATED |
| Version query | Header/manual and observed sample output | Runtime/library version and build fingerprint retrievable or package-bound | NOT_EVALUATED |
| Thread safety | Written contract | Global, instance, reentrant or process-only behavior explicit | NOT_EVALUATED |
| Global state | Written contract | Initialization, teardown, shared caches and ordering explicit | NOT_EVALUATED |
| Callback lifetime | Written contract | Sync/async invocation, retained pointers and thread context explicit | NOT_EVALUATED |
| Timeout support | Header/manual | Deadline semantics and cleanup after timeout explicit | NOT_EVALUATED |
| Cancellation support | Header/manual | Cancellation granularity, thread safety and result state explicit | NOT_EVALUATED |
| Repeated create/destroy | Written contract and stress test | Resource lifecycle deterministic and leak-free under supported use | NOT_EVALUATED |
| Crash behavior | Vendor statement and fault test | In-process risk and restart/isolation requirements explicit | NOT_EVALUATED |
| Logging/callback data | Header/manual | Destination, encoding, lifetime, secrets and disable controls explicit | NOT_EVALUATED |

## 3. Licensing and packaging matrix

| Question | Acceptance evidence | State |
| --- | --- | --- |
| May headers be used to build the private adapter? | Governing license clause or written grant | NOT_EVALUATED |
| May SDK libraries be copied to development/CI machines? | Governing license clause or written grant | NOT_EVALUATED |
| May runtime binaries be redistributed to customers? | Exact target/use grant and conditions | NOT_EVALUATED |
| Are notices, attribution or EULA presentation required? | Reviewed obligations list | NOT_EVALUATED |
| Are geographic, field-of-use, device or seat limits present? | Reviewed restrictions list | NOT_EVALUATED |
| Are static and dynamic linkage treated differently? | Reviewed clause mapping | NOT_EVALUATED |
| May SDK/version identifiers appear in SBOM/internal diagnostics? | Reviewed terms or written grant | NOT_EVALUATED |
| May owned test captures be stored and shared internally? | Corpus provenance record and consent | NOT_EVALUATED |

`redistribution_status` in a package manifest remains `provided_untrusted` until this matrix is
reviewed. The checker cannot grant rights.

## 4. Target matrix

No target is selected until the supplied SDK proves support. Each accepted row requires an exact
compiler/runtime compatibility statement and a separate plugin package manifest.

| OS | Architecture | Compiler/runtime | SDK artifact | Status |
| --- | --- | --- | --- | --- |
| Windows | x86-64 | NOT_EVALUATED | NOT_SUPPLIED | BLOCKED |
| Windows | ARM64 | NOT_EVALUATED | NOT_SUPPLIED | BLOCKED |
| Linux | x86-64 | NOT_EVALUATED | NOT_SUPPLIED | BLOCKED |
| Linux | ARM64 | NOT_EVALUATED | NOT_SUPPLIED | BLOCKED |
| Android | ARM64 | NOT_EVALUATED | NOT_SUPPLIED | BLOCKED |

Unsupported rows will be documented as unsupported; they will not be emulated or guessed.

## 5. Corpus and expected-result authority

M2 conformance requires owned or explicitly authorized images with:

- immutable file digest and provenance record;
- exact expected raw payload bytes;
- expected empty/binary/non-UTF-8 cases where supported;
- orientation, inversion, perspective and low-contrast labels where supported;
- truthful geometry expectations only when the SDK contract provides geometry;
- negative and malformed inputs; and
- permission to use the data in private CI and owner testing.

The vendor SDK must not be used as the sole oracle to manufacture expected answers for an
unreviewed corpus. Expected raw bytes need independent authority from symbol generation records,
owned payload records, or reviewed specification/corpus work.

## 6. Future adapter acceptance sequence

Adapter work may begin only after the mandatory contract rows are resolved.

1. Freeze the approved SDK version, target, hashes, license boundary, and private location.
2. Complete this audit as `PASSED`; unresolved non-critical limitations remain explicit.
3. Create a separate execution plan for one target and one authorized SDK version.
4. Keep vendor headers under `plugins/hanxin/vendor_adapter/` implementation scope only.
5. Map the runtime to the existing generic plugin ABI without public vendor types.
6. Produce one strict plugin package manifest and pass the M2.0 integrity checker.
7. Run export, ABI, lifecycle, thread-model, output-bound, corpus, CLI, Worker and MCP tests.
8. Run plugin-absent and plugin-crash/restart tests; choose process isolation when required by the
   audit.
9. Record license/SBOM evidence separately from runtime output.
10. Deliver one large-stage package to the owner for real SDK and corpus testing.

## 7. Stop conditions

Stop without adapter code when any of the following remains unknown or contradictory:

- calling convention;
- input or output ownership/lifetime;
- release functions;
- thread safety/global state;
- callback lifetime;
- target/compiler compatibility;
- binary use or redistribution rights; or
- corpus provenance and expected raw-byte authority.

The current audit meets this stop condition. M2.0 therefore delivers preparation and integrity
controls only; it does not claim Han Xin decoding.
