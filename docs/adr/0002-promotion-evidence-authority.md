# ADR 0002: Promotion evidence authority boundary

## Status

Accepted for the nonpublishing M1.12 workflow with the corrected repository identity and
owner-approved public visibility. Remote governance acceptance and workflow evidence remain
pending.

## Context

The M1.10 readiness checker can bind a clean Git source manifest to the exact install-manifest set
for `linux-x86_64`, `windows-mingw-x86_64`, and `windows-msvc-x86_64`. It also validates the shape
and subject bindings of external remote-CI, reproducibility, signature, and provenance records.
Those documents are supplied by the same caller that requests inspection, so they remain
`provided_untrusted`. A digest proves equality with named bytes; by itself it does not prove who
produced those bytes, which workflow ran, whether the workflow was authorized, or whether an
artifact was substituted or replayed.

M1.11 recorded the missing authority inputs without selecting a mechanism. The owner subsequently
approved repository `barning2grace-hash/aibc-product`, GitHub Actions artifact attestations,
protected `main`, a `release` environment with one required approver, a fixed Windows MinGW
producer, and evidence restricted to the same commit and current run attempt. The repository owner
identity was corrected on 2026-07-18 after the private repository was created; the earlier
`Barning/aibc-product` value referred to a different GitHub account. This approval does not
authorize publishing or creating credentials.

The repository owner changed `barning2grace-hash/aibc-product` to public on 2026-07-18 after a
read-only audit showed that the original private-repository plan could not expose the required
governance controls. Public visibility is now part of the selected authority boundary. A later
visibility change requires a new capability and governance review before any evidence is accepted.

## Decision

M1.12 selects GitHub Actions artifact attestations for a nonpublishing promotion-collection
workflow. Artifact transport, artifact names, workflow logs, and self-declared digest documents
remain insufficient authentication. The current readiness checker and all trust-dependent blockers
remain unchanged until a real remote run and governance audit produce reviewed evidence.

The selected identity is:

- repository `barning2grace-hash/aibc-product`;
- signer workflow
  `barning2grace-hash/aibc-product/.github/workflows/promotion-evidence.yml` from
  `refs/heads/main`;
- GitHub Actions OIDC issuer `https://token.actions.githubusercontent.com`;
- GitHub-hosted runners only;
- the source and signer digest equal to the active `GITHUB_SHA`;
- environment `release`, configured for protected branches, one reviewer, disabled self-review,
  and disabled administrator bypass where supported; and
- the current `GITHUB_RUN_ID` and `GITHUB_RUN_ATTEMPT`, bound into the signed collection subject.

A future mechanism may mark evidence verified only when an independently configured verifier binds
all of the following:

- product and product version;
- exact source commit and tree;
- source-index digest contract and digest;
- source-input digest and release-policy contract digest;
- exact profile ID and complete three-profile manifest-set digest;
- artifact/package subject digest computed from the received bytes;
- immutable issuer, repository, workflow, and builder identity;
- invocation or run-attempt identity and an explicit freshness/replay decision; and
- verification policy version plus trust-root identity.

The verifier configuration must be repository-owned, reviewed, immutable for the run, independent
of the evidence document, and unable to fetch a document-selected trust root or arbitrary network
resource. Missing or unsupported verification fails closed. A verified result must not silently
downgrade to `provided_untrusted` while satisfying a gate.

The workflow pins `actions/upload-artifact` v7.0.1, `actions/download-artifact` v8.0.1, and
`actions/attest` v4.1.0 by full commit SHA. It downloads GitHub CLI 2.94.0 from its immutable official
release and verifies its SHA-256 before use. The Windows MinGW producer uses only the
`windows-2022` image's preinstalled x86-64 GCC 12.2.0 and fails on path or version drift. Artifact
retention is seven days; evidence is never searched by display name or reused across runs.

## M1.12 aggregation contract

The M1.12 CI topology has separate producer and verifier roles:

1. Each exact profile job builds and installs from the same authenticated source revision into a
   fresh staging root.
2. The job generates the existing install manifest and treats the staged package plus manifest as
   one evidence subject.
3. Direct single-file artifact transport returns an immutable artifact ID and digest. Each producer
   also records its run ID, run attempt, and source revision as stored job outputs. The current
   aggregator downloads only the exported IDs and rejects any producer context that differs from
   its active run and attempt, including a partial rerun that retained earlier successful jobs.
4. After `release` approval, the aggregator recomputes and validates the source, profile manifests,
   release-policy contract, manifest-set digest, downloaded bytes, artifact digests, run ID, and run
   attempt in one strict collection record.
5. `actions/attest` signs the exact collection file. Pinned GitHub CLI verification uses the action's
   returned bundle and enforces repository, signer workflow/digest, source digest/ref, SLSA
   provenance type, GitHub OIDC issuer, and hosted-runner policy.
6. The workflow publishes nothing. A later reviewed task may consume a successful remote record;
   the final decision remains blocked unless every independent license, SBOM, runtime, remote-CI,
   reproducibility, signature, provenance, security, and clean-room gate also passes.

CI artifact upload/download remains a transport concern. Authentication attaches only to the
signed collection after the environment gate and explicit identity verification.

## Considered mechanisms

### Platform artifact attestations with workload identity

Selected for M1.12 because it binds hosted-CI identity and subjects without repository-held
long-lived signing keys. The selected repository's public visibility and API access were confirmed
on 2026-07-18. Public repositories support attestations on current GitHub plans, while
private/internal use requires supported GitHub Enterprise Cloud capability. Live branch and
environment governance must still pass before a remote run is accepted.

### Sigstore-compatible bundle verification

This can provide portable signed bundles and transparency evidence. It would add verifier tooling
or a dependency and requires reviewed roots, identity policy, offline/network behavior, version
pinning, license inventory, and update/incident handling. It is a candidate, not the current
decision.

### Offline project signing key

This can avoid a hosted-CI-specific trust service, but introduces key generation, custody, access,
rotation, recovery, revocation, and independent-verification responsibilities. No custodian or key
policy is authorized. It is a candidate, not the current decision.

### Checked-in or caller-supplied digest approval

This is useful for deterministic correlation and review records, but is insufficient as the sole
authority because the policy or caller can assert both the subject and its digest. It may be an
additional approval layer only after repository governance itself is explicitly part of the trust
model.

## Threats and required negative tests

Any future implementation must cover at least:

- artifact substitution after build;
- manifest/package digest disagreement;
- missing, duplicate, extra, or unknown profile;
- mutable artifact-name collision;
- source commit, tree, policy, or workflow-ref mismatch;
- untrusted fork or pull-request producer;
- rerun, run-attempt confusion, stale evidence, and replay;
- issuer, subject, builder, repository, or trust-root mismatch;
- expired or revoked signing material;
- malformed, oversized, duplicate-key, non-finite, or nested evidence input beyond schema limits;
- symlink, reparse point, device, UNC, alternate data stream, and time-of-check/time-of-use path
  attacks; and
- verifier/network unavailability without fail-open behavior.

## Consequences

- M1.12 creates a locally reviewable workflow and collection contract, not remote trusted state.
- Existing v1.0/v1.1 readiness output and all production behavior remain stable.
- Only the environment-gated aggregator receives OIDC/attestation write permissions; producers
  remain `contents: read`.
- Exact three-profile aggregation is implemented structurally, including fixed MinGW 12.2.0, but
  cannot be claimed as executed until a remote workflow run succeeds.
- GitHub branch/environment rules remain externally configured facts; public-repository capability
  alone does not prove that those rules are active.
- A later checker-integration task requires the real attestation bundle, collection record, workflow
  run URL/ID, environment audit, and a separate reviewed Execution Plan.
