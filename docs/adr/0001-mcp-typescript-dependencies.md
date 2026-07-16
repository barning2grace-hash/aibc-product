# ADR 0001: TypeScript dependencies for the M0 MCP adapter

## Status
Accepted for M0.

## Context
The MCP adapter must implement the stable stdio protocol and validate checked-in JSON Schema Draft 2020-12 documents. Reimplementing MCP or schema validation would add protocol and security risk. Native targets must remain independent of Node.

## Decision
- Use the official `@modelcontextprotocol/sdk` 1.29.0 package and pin MCP behavior to revision 2025-11-25.
- Use `zod` 4.4.3 as the SDK's required peer dependency.
- Depend directly on `ajv` 8.20.0 for strict Draft 2020-12 input/output validation.
- Pin all direct and transitive versions in `package-lock.json`; CI uses `npm ci --ignore-scripts`.
- Keep all packages under `services/aibc-mcp`. Native configure, build and tests never require Node.

## Security, license and size
The direct packages use permissive licenses recorded in `THIRD_PARTY_NOTICES.md`. The lockfile is the supply-chain inventory source. The adapter starts no network listener, performs no runtime package download, and exposes only stdio.

## Alternatives
- Handwritten MCP framing was rejected because it would duplicate a changing standard.
- Importing Ajv only as an SDK transitive dependency was rejected because undeclared imports are unstable.
- The prerelease v2 SDK was rejected for M0 compatibility.

## Consequences
Node dependencies affect only the optional adapter. Version upgrades require a new review, lockfile diff, protocol tests and an ADR update.
