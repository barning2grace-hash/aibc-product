# M0 Public Contracts

## C ABI ownership

- All SDK exports use the `aibc_v1_` prefix. Public structures are C11-compatible and contain no C++ or third-party types.
- Runtime, Scanner, ResultSet and CancelToken are opaque. Passing `NULL` to a release function is a no-op; double release or use-after-release is caller error.
- Runtime copies plugin paths during creation. Scanner retains the runtime's internal state, so the public Runtime handle may be released first.
- ResultSet copies plugin result data into host-owned storage. Result and diagnostic views are borrowed until ResultSet release.
- Capability views are borrowed until Runtime release. Borrowed views are immutable, remain stable while their owner lives, and must never be freed by the caller; release must not race with access.
- Image pixels and scan options are borrowed only for the synchronous decode call.
- `NO_SYMBOL` is a successful scan outcome with a non-null empty ResultSet.
- Last-error data is thread-local, bounded, and never contains input payloads, pixels, full paths, or plugin diagnostics.
- The checked-in `*_MIN_SIZE` constants freeze the initial ABI-v1 structure prefixes. Output functions clear and write only their known prefix, report the implementation size, and leave caller extension bytes untouched.

## Threading

- Runtime capability queries and scanner creation may run concurrently.
- ResultSet is immutable after publication; release must not race with access.
- Plugin calls follow the declared model: no host lock for `REENTRANT`, per-instance lock for `INSTANCE_SERIAL`, and process-wide serialization for `GLOBAL_SERIAL`, including discovery, create/configure/self-test, decode and destroy.
- `PROCESS_ISOLATED` plugins are rejected by the M0 in-process host. Production process isolation is deferred.
- M0 native `timeout_ms` must be zero; nonzero values are rejected because an in-process call cannot be terminated safely. CancelToken is a thread-safe preflight cancellation flag. MCP deadlines are enforced by terminating the isolated Worker.

## Plugin result and loading boundary

- Plugin paths are explicit, absolute, canonical local regular files. The host rejects symlink/reparse final components and Windows UNC, device and ADS paths; it uses restricted DLL search flags on Windows and an already-open descriptor on Linux.
- Result-sink callbacks catch all C++ exceptions at the callback boundary. Symbol data is committed transactionally only after a complete `begin`/symbology/raw-bytes/`end` sequence, valid UTF-8 text metadata, finite confidence and all aggregate limits pass.
- Warnings are copied into ResultSet diagnostics with code 1. Diagnostics and all symbol bytes remain owned by the ResultSet.
- M0 schema geometry remains `null` and validation remains `unknown`; geometry and validation sink callbacks are deliberately deferred rather than simulated.
- Plugin signatures, hashes and a production trust store remain deferred. Explicit path authorization is not a binary provenance guarantee.

## Gray8 fixture v1

The format is an owned, uncompressed test fixture rather than a general image format.

| Offset | Size | Field |
| --- | ---: | --- |
| 0 | 8 | ASCII magic `AIBCGRY1` |
| 8 | 4 | little-endian version, exactly 1 |
| 12 | 4 | header size, exactly 40 |
| 16 | 4 | pixel format, exactly Gray8 (1) |
| 20 | 4 | width |
| 24 | 4 | height |
| 28 | 4 | row stride |
| 32 | 8 | payload size |

The payload immediately follows the header. It must equal `stride * height`, the file must contain no trailing bytes, dimensions are at most 16384, and payload size is at most 64 MiB.

## Worker JSONL v1

Each request and response is one strict UTF-8 line. Request lines are limited to 65536 bytes. Response lines are limited to 16 MiB, derived from the 4 MiB host result arena plus base64 and JSON escaping overhead; a producer-side overflow becomes one bounded `response_too_large` error. Empty, malformed, duplicate-key, nested, non-UTF-8, overlong and unknown-field requests are rejected without terminating the worker.

Requests contain `protocol_version`, `request_id`, `method` and method-specific scalar fields. Methods are `capabilities`, `decode`, and `shutdown`. Decode accepts only an explicit local fixture path that remains inside a startup allow-root.

The worker never invokes a shell. stdout contains only JSONL responses; stderr contains bounded operational codes.

## CLI and MCP limitations

- CLI and MCP return deterministic `no_symbol` for a valid fixture because M0 has no decoder.
- MCP supports local `file_uri` input only. Other schema-declared descriptors return `unsupported_format` or `source_unavailable` without fetching data.
- The only M0 scan profile is `default` and the only accepted trace level is `none`; richer profiles and tracing remain deferred.
- Configured roots must be absolute canonical directories. Client roots are re-read for every decode, intersected with configured roots, and any changed intersection closes the old Worker before a new request. Native file reads use the same verified open handle for type/root/size checks and payload reads.
- The MCP supervisor passes an explicit minimal environment, empties executable/loader search paths, fixes the child working directory, uses `shell:false`, rejects invalid UTF-8 Worker output, and suppresses untrusted Worker/plugin stderr.
- Decoded payload fields are always labeled `payload_trust: "untrusted_data"` and are never placed in tool descriptions, prompts, logs, command arguments, or compact text summaries.
- Remote MCP, image-file decoding, plugin signatures, binary integrity verification and production isolation are deferred.
