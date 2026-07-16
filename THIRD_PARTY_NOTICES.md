# Third-Party Notices

The native core, C ABI, CLI and worker have no third-party production dependency.

The optional TypeScript MCP adapter directly depends on:

- `@modelcontextprotocol/sdk` 1.29.0 - MIT License.
- `zod` 4.4.3 - MIT License.
- `ajv` 8.20.0 - MIT License.

Development-only TypeScript, ESLint, type-definition and formatting packages are pinned in `services/aibc-mcp/package-lock.json`. Python `jsonschema` 4.25.1 is a test-only dependency. The lockfile is authoritative for the complete Node dependency graph and integrity hashes.
