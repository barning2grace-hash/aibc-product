# 10/10 Architecture Scorecard and Delivery Gates

“10/10” here means the design addresses all ten required dimensions with auditable acceptance criteria. It does not claim the unimplemented product already has perfect recognition.

## Design scorecard

1. Clean-room independence — 1/1  
   Separate repos, roles, permissions, provenance and similarity audit.

2. Standards traceability — 1/1  
   Every normative behavior maps to a standard clause, requirement ID and test.

3. Stable native ABI — 1/1  
   C ABI, versioning, ownership, export control and cross-compiler rules defined.

4. Han Xin integration — 1/1  
   Replaceable plugin, capability manifest, thread model and process isolation.

5. AI-ready decoding — 1/1  
   Soft observations, model manifests, uncertainty and deterministic validation.

6. MCP interoperability — 1/1  
   Standard tools/resources/prompts, stdio and remote HTTP, versioned schemas.

7. Security and privacy — 1/1  
   Image, path, SSRF, plugin, prompt-injection, auth and retention controls.

8. Performance architecture — 1/1  
   Zero-copy views, ROI routing, bounded workspaces, profiling, replay and budgets.

9. Verification system — 1/1  
   Standard, synthetic, real, negative, differential, fuzz, ABI and benchmark suites.

10. Maintainability and delivery — 1/1  
    Modular releases, ADRs, CI matrices, SBOM, reproducible/pinned dependencies and quality gates.

Total design completeness: 10/10.

## Implementation gates

### M0 — Repository and contracts
- Builds with GCC, Clang and MSVC configurations.
- C ABI compiles from C and C++.
- Mock decoder plugin loads and returns deterministic `no_symbol`.
- CLI emits schema-valid JSON.
- MCP health/capabilities work.
- Export-symbol checks pass.
- No ZBar/ZXing identifiers or dependencies.

### M1 — Image foundation
- validated `ImageView`;
- checked arithmetic;
- gray/Y-plane views;
- ROI and orientation;
- workspace reuse;
- fuzz target;
- deterministic trace.

### M2.0 — Plugin package readiness (pre-adapter)
- strict versioned manifest and check-result schemas;
- exact regular-file basename, size, and SHA-256 binding;
- duplicate-key, unknown-field, path-link, target, range, and expectation rejection;
- no binary mapping, execution, dynamic loading, discovery, or runtime authorization;
- capability, provenance, license, and redistribution claims remain `provided_untrusted`;
- SDK contract audit remains `BLOCKED` until owner-approved artifacts and facts are supplied.

Passing M2.0 does not satisfy the M2 vertical-slice gate and does not prove Han Xin decoding.

### M2 — Han Xin vertical slice
- authorized SDK adapter;
- manifest and capabilities;
- raw bytes/text/geometry mapping;
- thread model enforced;
- owned conformance corpus;
- CLI and MCP decode end to end;
- plugin absence/crash handled.

### M3–M5 — Native 1D
For Code 39, EAN/UPC, Code 128:
- standard traceability;
- clean positive vectors;
- negative/near-miss tests;
- real capture set;
- false-positive budget;
- sanitizer/fuzz coverage;
- benchmark against fixed product targets.

### M6–M7 — Native 2D
For QR Model 2 and Data Matrix ECC 200:
- geometry, grid, placement, ECC and parser tests;
- all supported data modes;
- malformed symbols;
- perspective/rotation/occlusion;
- exact raw-byte match;
- bounded decoder behavior.

### M8 — Robust and AI
- AI fallback never reduces deterministic correctness;
- calibrated confidence on held-out data;
- multi-frame fusion;
- curved/blurred/reflective cases;
- model provenance and hash;
- CPU-only fallback;
- privacy and adversarial tests.

## Release gate
No public release until:
- the fail-closed packaging policy reports no governance or declared-platform runtime blockers and
  no staged-content blocker for any declared profile;
- the promotion result binds one verified clean source revision to the exact three-profile
  manifest set, and package contents are authenticated by a reviewed authority rather than merely
  supplied as self-declared manifests;
- remote CI, independent reproducibility, signature, and provenance evidence is verified under a
  reviewed trust policy; `provided_untrusted` evidence never satisfies these gates;
- CI artifact upload/download and caller-supplied hashes are transport and correlation only; a
  successful M1.12 aggregator must bind the exact three current-attempt artifact IDs and manifests,
  immutable GitHub repository/workflow identity, source revision, policy contract, run attempt, and
  manifest-set digest into the environment-gated attested collection defined by ADR 0002;
- local workflow/schema tests are not remote attestation evidence; the exact protected-main run,
  release approval, returned bundle, verification result, and GitHub environment configuration must
  be reviewed before any trust-dependent gate changes;
- ABI compatibility test against prior release;
- all security gates;
- SBOM/license inventory;
- corpus provenance audit;
- clean-room audit;
- p50/p95/p99 and false-positive targets;
- documented limitations;
- recovery tests for missing/crashed plugins.
