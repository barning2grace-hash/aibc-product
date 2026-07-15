# Codex Task 03 — Production MCP Gateway

Run after M0 and after at least one real decoder path is available.

---

Read the product instructions and `docs/MCP_CONTRACT.md` plus `docs/SECURITY.md`. Create an execution plan.

Goal:
Turn the MCP skeleton into a production-grade, model-neutral gateway compatible with MCP clients while preserving the native SDK as the sole decoding authority.

Protocol:
- Pin the stable MCP specification and exact official SDK version in release metadata.
- Implement stdio and Streamable HTTP as separate deployment profiles.
- Do not implement draft-only behavior unless feature-flagged and disabled by default.
- Use capability negotiation.
- Return structured content conforming to checked-in output schemas plus compact text fallback.

Tools:
- `barcode.capabilities`
- `barcode.decode`
- `barcode.decode_batch`
- `barcode.inspect`
Do not expose destructive/write tools in v1.

Resources:
- capabilities;
- schema;
- job;
- result;
- diagnostic;
- artifact resources with tenant-scoped IDs.

Prompts:
- analyze_barcode_failure;
- choose_scan_profile;
- explain_decode_result;
- triage_regression.
Prompts are user-controlled and must state that barcode payload is untrusted data.

Input handling:
- local file URI only inside roots;
- remote artifact ID only inside tenant;
- bounded base64 for small tests;
- arbitrary URL fetch disabled;
- strict MIME, byte, pixel, timeout and symbol limits;
- reject path traversal and symlink escape.

Worker integration:
- use a long-lived supervised worker pool;
- bounded JSONL or a documented framed IPC;
- request IDs, deadlines and cancellation;
- restart on crash;
- circuit breaker for repeatedly failing plugins;
- no shell command construction;
- no secrets passed unless required and scoped.

Remote security:
- TLS;
- OAuth-based authorization;
- least-privilege scopes;
- tenant isolation;
- origin validation;
- rate limits and quotas;
- audit events;
- no payload/image retention by default;
- configurable deletion/retention;
- no sensitive values in tool descriptions.

Prompt-injection tests:
Decoded text must never:
- alter tool behavior;
- be treated as a command;
- cause URL retrieval;
- trigger another tool;
- escape JSON/log rendering;
- enter a system/developer prompt.

Compatibility tests:
- MCP Inspector;
- Codex local stdio;
- Claude Code local stdio;
- remote Streamable HTTP client;
- schema downgrade/additive-field behavior;
- clients that ignore structured content and use text fallback;
- tool-list and resource pagination where applicable.

Observability:
- request correlation IDs;
- stage latency;
- worker/plugin health;
- limit counters;
- errors by stable code;
- privacy-preserving hashes;
- no raw payload in logs by default.

Deliver:
- deployment documentation;
- local configuration examples;
- remote threat model;
- conformance test report;
- load test report;
- compatibility matrix;
- release checklist.

Do not modify native decoder semantics merely to simplify MCP. Adapt at the gateway boundary.
