# CI Supply-Chain Dependencies

CI tools and actions are build/test infrastructure only. They are not linked into, installed with,
or loaded by the AIBC native SDK, CLI, Worker, Mock Plugin, or MCP service. Updating any entry below
requires a commit/SHA, license, runtime, input/output, network, and permission review plus workflow
contract tests.

## GitHub Actions

| Component | Reviewed version | Immutable reference | License | Scope |
| --- | --- | --- | --- | --- |
| `actions/checkout` | 4.2.2 | `11bd71901bbe5b1630ceea73d27597364c9af683` | MIT | Source checkout with persisted credentials disabled |
| `actions/setup-node` | 4.4.0 | `49933ea5288caeca8642d1e84afbd3f7d6820020` | MIT | MCP test job only |
| `actions/upload-artifact` | 7.0.1 | `043fb46d1a93c77aae656e7c1c64a875d1fc6a0a` | MIT | Direct single-file promotion-manifest transport |
| `actions/download-artifact` | 8.0.1 | `3e5f45b2cfb9172054b4087a40e8e0b5a5461e7c` | MIT | Current-run artifact-ID download with digest mismatch failure |
| `actions/attest` | 4.1.0 | `59d89421af93a897026c735860bf21b6eb4f7b26` | MIT | Environment-gated SLSA provenance attestation |

All workflow `uses:` references are full 40-character commit SHAs. Tags in comments are review
labels only and are not executed references.

## GitHub CLI verifier

The promotion aggregator downloads `gh_2.94.0_linux_amd64.tar.gz` only from the immutable official
GitHub CLI release URL. The expected SHA-256 is
`a757f1ba6db18f4de8cbadb244843a5f89bc75b5e7c6fc127d2bd77fbd12ed62`; extraction and use stop if
the digest or exact version string differs. GitHub CLI is MIT licensed and runs only in the
nonpublishing verification job.

## Hosted toolchains

- Ubuntu producers use the versioned `ubuntu-24.04` runner label and its GCC/Ninja/CMake tools.
- MSVC and MinGW producers use `windows-2022` rather than `windows-latest`.
- The MinGW promotion producer requires the preinstalled x86-64 GCC and G++ version 12.2.0 at the
  reviewed Chocolatey path. Drift fails the job; CI does not download an unreviewed replacement.
- MinGW compiler/runtime licenses are not a redistribution decision. The release policy continues
  to forbid bundling `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, and `libwinpthread-1.dll` until their
  redistribution review is complete.

GitHub-hosted runner images can change behind a versioned OS label. Every promotion run therefore
records the GitHub run identity, and version fences fail closed where this slice relies on an exact
tool version. A future fully reproducible builder requires a separately reviewed immutable image.
