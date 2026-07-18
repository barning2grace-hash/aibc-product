# ADR 0002: Promotion evidence authority boundary

## Status

Proposed and blocked pending owner-supplied governance inputs.

## Context

The M1.10 readiness checker can bind a clean Git source manifest to the exact install-manifest set
for `linux-x86_64`, `windows-mingw-x86_64`, and `windows-msvc-x86_64`. It also validates the shape
and subject bindings of external remote-CI, reproducibility, signature, and provenance records.
Those documents are supplied by the same caller that requests inspection, so they remain
`provided_untrusted`. A digest proves equality with named bytes; by itself it does not prove who
produced those bytes, which workflow ran, whether the workflow was authorized, or whether an
artifact was substituted or replayed.

The current GitHub workflows do not exchange package artifacts between jobs, do not run the
Windows MinGW promotion profile, and intentionally have no identity-token, attestation, release,
package, or deployment write permission. No repository identity, immutable release workflow,
protected environment, evidence issuer, trust root, signing-key custodian, or revocation policy has
been approved for AIBC.

## Decision

M1.11 defines the authority boundary but does not select or implement an authority mechanism.
Artifact transport, artifact names, workflow logs, and self-declared digest documents are not
accepted as authentication. The current readiness checker and all trust-dependent blockers remain
unchanged.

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

Before implementation, the owner must approve these non-secret governance inputs:

1. repository and organization identity;
2. immutable workflow identity and allowed builder identities;
3. protected branch, tag, or environment rules and required reviewers;
4. issuer and trust-root distribution, rotation, expiry, and revocation policy;
5. accepted run attempts, retention period, freshness window, and replay policy;
6. the Windows MinGW CI toolchain source and pinned version; and
7. verifier implementation or dependency, pinned version, license, update process, and failure
   ownership.

## Future aggregation contract

The future CI topology has separate producer and verifier roles:

1. Each exact profile job builds and installs from the same authenticated source revision into a
   fresh staging root.
2. The job generates the existing install manifest and treats the staged package plus manifest as
   one evidence subject.
3. Transport stores that subject without changing its identity. A mutable artifact display name is
   never the sole selector.
4. A nonpublishing aggregation job obtains all three subjects by authenticated identifiers and
   verifies their producer attestations before parsing their manifests.
5. The aggregator rejects a missing, extra, duplicate, unknown, replayed, fork-produced, expired,
   or mismatched subject. It recomputes package, manifest, source, policy, and
   `aibc-profile-manifest-set-v1-sha256` bindings from the received bytes.
6. Only the authenticated collection is passed to a future reviewed readiness-verifier interface.
   The final promotion decision remains blocked unless every independent license, SBOM, runtime,
   remote-CI, reproducibility, signature, provenance, security, and clean-room gate also passes.

CI artifact upload/download is therefore a transport concern, not the trust decision. Adding those
actions, their permissions, or the missing MinGW producer is a separate implementation task after
the inputs above are approved.

## Considered mechanisms

### Platform artifact attestations with workload identity

This can bind hosted-CI identity and subjects without repository-held long-lived signing keys. It
still requires reviewed repository/workflow identity, protected-environment policy, issuer and
verifier configuration, permission changes, supported repository capabilities, and negative tests
for fork, rerun, replay, and workflow-ref substitution. It is a candidate, not the current
decision.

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

- M1.11 creates no new trusted state and cannot make a release ready.
- Existing v1.0/v1.1 readiness output and all production behavior remain stable.
- GitHub Actions permissions and dependencies remain unchanged.
- Exact three-profile aggregation cannot be claimed while the MinGW producer and authenticated
  transport/verifier are absent.
- The next implementation slice is blocked on the seven reviewed governance inputs above. Once
  supplied, it requires its own Execution Plan, dependency/permission review, schemas, fuzz and
  negative tests, CI dry run, complete diff review, and nonpublishing Outcome.
