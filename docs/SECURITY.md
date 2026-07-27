# Security and Trust Model

## Assets
- customer images and decoded payloads;
- proprietary Han Xin SDK;
- AI models;
- corpus and labels;
- plugin binaries;
- remote-service credentials;
- diagnostics and traces.

## Threats and controls

### Malformed image memory attacks
Controls:
- maximum width, height, planes, stride, total pixels and arithmetic overflow checks;
- no implicit `width * height * channels` without checked arithmetic;
- fuzz all pixel formats and decoders;
- ASan/UBSan/MSan where practical;
- worker isolation for risky plugins.

### Decompression bombs
Core accepts raw pixel views. File decoding belongs in a sandboxed adapter with decoded-size limits.

### Path traversal and symlink escape
- canonicalize;
- enforce MCP roots;
- reject `..`, device paths and root escape;
- open-then-verify where race conditions matter.

### SSRF
- no arbitrary URL fetch by default;
- if enabled, allowlist schemes/hosts, block private/link-local/metadata ranges, cap redirects and size.

### Barcode prompt injection
- payload is untrusted data;
- no automatic actions;
- no prompt interpolation;
- escaped structured output;
- explicit user-approved downstream workflow.

### Plugin compromise/crash
- treat package manifests, capability declarations, provenance, license, and redistribution claims
  as untrusted input until separately audited;
- bind a bounded regular-file snapshot to exact basename, size, and SHA-256 before review;
- reject Windows UNC/device namespaces, alternate data streams, reserved device names, and ambiguous
  drive-relative paths before plugin-package file access;
- do not execute or dynamically load a binary during package preflight;
- hashes provide byte correlation, not authenticity, safety, authorization, or license approval;
- future loading must retain the verified handle or revalidate immediately before loading to avoid
  time-of-check/time-of-use substitution;
- signatures and allowlists under a reviewed trust policy;
- process isolation option;
- least privilege;
- time/memory/output limits;
- circuit breaker and health state.

### Supply-chain risk
- pinned dependencies;
- SBOM;
- license inventory;
- reproducible builds where possible;
- provenance and signatures;
- no runtime package download.

### Remote MCP compromise
- TLS and authorization;
- least-privilege scopes;
- per-tenant storage;
- no secrets in tool descriptions;
- origin validation;
- audit logs;
- rate limits;
- tool input/output validation.

### Data leakage
- traces contain hashes and metadata by default, not pixels/payloads;
- explicit opt-in for artifact retention;
- configurable retention/deletion;
- sensitive log redaction.

## Security gates
- threat model updated for every new external input;
- fuzz target for every new parser;
- negative tests for every new path/URI/input mode;
- dependency and license scan;
- exported-symbol audit;
- secret scan;
- remote deployment review.
