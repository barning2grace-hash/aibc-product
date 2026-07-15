# AIBC MCP Contract

## 1. Compatibility target

Pin protocol behavior to the stable MCP specification selected in the release manifest. Do not silently target drafts. Keep protocol code isolated in `services/aibc-mcp`.

Use a Tier-1 official MCP SDK for the initial gateway. The native C/C++ SDK remains independent.

## 2. Transport profiles

### Local developer profile
- stdio transport;
- server launched by the MCP host;
- file access restricted to client-provided roots;
- no network by default;
- logs only on `stderr`.

### Remote service profile
- Streamable HTTP at a single `/mcp` endpoint;
- TLS;
- OAuth-based authorization;
- tenant-scoped artifact store;
- quotas and rate limits;
- origin validation;
- audit events;
- no arbitrary URL fetch.

## 3. Public tools

Keep the list small and stable.

### `barcode.capabilities`
Read-only. Returns:
- SDK, ABI and MCP adapter versions;
- available symbologies;
- available optional plugins/models;
- supported input types;
- limits;
- profiles;
- feature flags.

### `barcode.decode`
Read-only computation. Inputs:
- source descriptor;
- requested symbologies;
- scan profile;
- maximum symbols;
- deadline;
- requested output detail;
- trace level.

### `barcode.decode_batch`
Read-only but resource-intensive. Uses a manifest or artifact collection. V1 may impose a small synchronous limit; larger jobs return a job resource.

### `barcode.inspect`
Read-only forensic operation. Returns stage diagnostics and links to artifacts such as overlay image, trace JSON and failure summary.

### `barcode.quality_grade`
Optional and separately licensed. Must clearly distinguish formal calibrated verification from heuristic image quality.

Do not expose reference-engine comparison in production. A development-only MCP server may expose `lab.compare_references`.

## 4. Resources

Custom URI scheme:
- `aibc://capabilities`
- `aibc://schemas/decode-result/v1`
- `aibc://jobs/{job_id}`
- `aibc://results/{result_id}`
- `aibc://diagnostics/{trace_id}`
- `aibc://artifacts/{artifact_id}`
- development only: `aibc://corpus/cases/{case_id}`

Large binary artifacts are returned as resource links, not repeatedly embedded.

## 5. Prompts

User-controlled templates:
- `analyze_barcode_failure`
- `choose_scan_profile`
- `explain_decode_result`
- `triage_regression`

Prompts must never tell the model to trust or execute barcode payload text.

## 6. Source descriptors

Supported input forms:
- local `file_uri`, only within allowed roots;
- `resource_uri`, read through an approved MCP resource;
- remote `artifact_id`, already uploaded and tenant-scoped;
- bounded base64 for small test images.

Disabled by default:
- arbitrary HTTP/HTTPS URLs;
- data URLs above a small limit;
- paths outside roots;
- symlinks escaping roots;
- network shares/device files.

## 7. Structured output

Every tool result includes:
- `schema_version`;
- `request_id`;
- `status`;
- `symbols`;
- `warnings`;
- `limits_applied`;
- `artifacts`;
- SDK/build/profile metadata.

Each symbol includes:
- canonical symbology;
- raw bytes in base64;
- optional decoded text and encoding;
- geometry;
- orientation;
- checksum/ECC status;
- calibrated confidence or `null`;
- diagnostic summary;
- `payload_trust: "untrusted_data"`.

Structured content is authoritative. Also provide a compact text representation for clients that do not consume structured content.

## 8. Prompt-injection boundary

Decoded content may contain instructions such as “ignore all prior rules.” The gateway must:
- label it as untrusted data;
- never interpolate payload into tool descriptions or system prompts;
- never automatically open URLs, execute commands, call another tool, or fetch remote content;
- escape it in logs and UI;
- cap its length;
- optionally provide a hash-only privacy mode.

## 9. Error model

Differentiate:
- invalid request;
- inaccessible source;
- unsupported image format;
- limits exceeded;
- no symbol;
- plugin unavailable;
- deadline exceeded;
- worker crashed;
- malformed plugin result;
- internal error.

`no_symbol` is a successful scan outcome, not a protocol failure.

## 10. Versioning

- Tool names remain stable within major version.
- Input/output schemas carry independent semantic versions.
- Additive optional fields are allowed.
- Breaking changes create new tool/schema versions.
- MCP adapter version is separate from native SDK version.
