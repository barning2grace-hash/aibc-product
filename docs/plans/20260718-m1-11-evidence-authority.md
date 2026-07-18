# M1.11 Promotion Evidence Authority Design

## Goal

Define the reviewable authority boundary for authenticating package-content and remote-CI evidence,
and define a fail-closed cross-job aggregation design for the exact M1 promotion profile set. This
slice must make the missing governance and trust-root inputs explicit without changing the current
readiness result, production behavior, public ABI, Worker protocol, MCP protocol, or release state.

The design baseline is source revision
`992261a16f3b58d990f0e60625e90c7373c806a3` on branch
`feat/m1-image-foundations`.

## Non-goals

- Do not implement a signature or attestation verifier.
- Do not create, select, generate, import, or store a signing key, certificate, OIDC identity, TUF
  root, repository identity, protected-environment rule, or approval credential.
- Do not grant `id-token: write`, `attestations: write`, package, release, deployment, or other write
  permissions to CI.
- Do not add artifact upload/download actions, a MinGW CI toolchain, a cryptographic dependency, or
  another production dependency before their exact versions, provenance, license, and authority are
  reviewed.
- Do not clear `PACKAGE_CONTENT_ATTESTATION_MISSING`, `REMOTE_CI_EVIDENCE_MISSING`,
  `REPRODUCIBLE_BUILD_EVIDENCE_MISSING`, `SIGNATURE_EVIDENCE_MISSING`, or
  `PROVENANCE_EVIDENCE_MISSING`.
- Do not change the release-readiness v1.0/v1.1 schemas or CLI behavior.
- Do not implement ROI, orientation, Gray8 span behavior, workspace, trace changes, Worker 1.1,
  MCP 1.1, image-file decoding, or any barcode algorithm.
- Do not publish, push, tag, deploy, or produce a release candidate.

## Inputs and authority

- Requirement IDs:
  - `M1.11-AUTHORITY-BOUNDARY`
  - `M1.11-AGGREGATION-DESIGN`
  - `M1.11-FAIL-CLOSED`
- Architecture and policy documents:
  - `AGENTS.md`
  - `PLANS.md`
  - `docs/ARCHITECTURE.md`
  - `docs/SECURITY.md`
  - `docs/QUALITY_GATES.md`
  - `docs/PACKAGING_AND_LICENSE_READINESS.md`
  - `docs/plans/20260717-m1-10-promotion-evidence.md`
- Existing implementation and tests:
  - `tools/check_release_readiness.py`
  - `tools/test_check_release_readiness.py`
  - `tools/create_source_revision_manifest.py`
  - `.github/workflows/native.yml`
  - `.github/workflows/policy-mcp.yml`
- Current authority:
  - The repository only authorizes deterministic local inspection. Source, install, and external
    evidence manifests are self-declared `provided_untrusted` inputs.
  - No authenticated evidence issuer, verifier trust root, immutable builder identity, protected
    release environment, or MinGW CI producer has been approved.
  - Therefore this slice is authorized to define contracts and gates only. It is not authorized to
    upgrade evidence trust or to make a promotion decision.

## Constraints

- Clean-room: no access to or use of prohibited barcode projects, code, tests, naming, tables, or
  structures; no barcode algorithm work.
- ABI: no public C ABI, plugin ABI, export-list, structure-layout, calling-convention, Worker, CLI,
  or MCP change.
- Security:
  - Artifact transport, artifact names, workflow output, and self-declared hashes are not an
    authentication authority.
  - Every future verifier must bind artifact bytes, exact source revision, policy contract digest,
    profile identity, builder identity, workflow identity, invocation/run identity, and freshness.
  - Verification must reject missing, duplicate, unknown, replayed, fork-produced, or mismatched
    evidence and must not fetch arbitrary network resources from document-controlled URLs.
  - CI remains read-only and nonpublishing in this slice.
- Performance: design only; no runtime or package-size impact.
- Portability: preserve the exact profile IDs `linux-x86_64`, `windows-mingw-x86_64`, and
  `windows-msvc-x86_64`; do not infer cross-platform ABI equality.
- Dependencies: add none.

## Proposed design

### Authority decision gate

Record the candidate authority mechanisms and their prerequisites in an ADR. No mechanism is
selected until the owner provides and reviews the following non-secret inputs:

1. repository and organization identity;
2. allowed immutable workflow identity and builder identities;
3. protected branch/tag/environment and reviewer policy;
4. attestation issuer and trust-root distribution/rotation policy;
5. artifact retention, replay window, and incident-revocation policy;
6. approved MinGW CI toolchain source and version;
7. verifier implementation/dependency choice, version pinning, license, and update process.

A self-declared digest record may be used for deterministic correlation but must never clear an
authenticated-evidence gate.

### Future cross-job data flow

Each exact profile job will install into a fresh staging root and generate its install manifest.
The job will expose the staged package and manifest as one immutable evidence subject. A later,
separate aggregation job will:

1. address each artifact by an authenticated identifier, not by a mutable display name alone;
2. verify the producer attestation against the reviewed issuer, repository, workflow, source
   revision, builder, run attempt, and profile predicate;
3. reject duplicates, missing profiles, extra profiles, digest disagreement, path ambiguity, and
   evidence from pull requests or untrusted forks;
4. reconstruct the exact three-profile manifest set and recompute the existing
   `aibc-profile-manifest-set-v1-sha256` digest;
5. invoke the readiness checker only after all three subjects are authenticated; and
6. emit a nonpublishing promotion report whose decision remains blocked unless every independent
   policy gate is satisfied.

Transport and authentication remain separate stages. Downloading an artifact does not make it
trusted. The current checker remains unchanged until a verifier contract and authority mechanism
are approved and negative-tested.

### Failure behavior

- Any absent governance input leaves the related gate blocked.
- Any unavailable or unsupported verifier fails closed; it cannot downgrade to
  `provided_untrusted` while reporting success.
- Any partial profile set, unknown profile, duplicate profile, manifest mutation, or source/policy
  mismatch is a deterministic error.
- A rerun or replay is accepted only if the future policy explicitly allows its authenticated run
  identity and freshness window.
- No protocol stdout, package, or public API behavior changes in this design slice.

## File-level plan

- Create `docs/adr/0002-promotion-evidence-authority.md` to record evaluated authority mechanisms,
  the no-selection decision, prerequisites, threat model, and future verification contract.
- Update `docs/PACKAGING_AND_LICENSE_READINESS.md` with the authority boundary, exact aggregation
  sequence, current MinGW CI gap, and required owner inputs.
- Update `docs/QUALITY_GATES.md` so artifact transport is explicitly insufficient and the future
  authenticated collection requirements are auditable.
- Update this Execution Plan continuously and record the final commands, results, deviations, and
  remaining blockers in Outcome.

No production, schema, test, workflow, dependency, ABI, export, Worker, MCP, or package file is
planned to change.

## Tests and evidence

- Run `python -B tools/check_policy.py --root .`.
- Run `python -B tools/test_check_policy.py --policy tools/check_policy.py`.
- Run `python -B tools/test_check_release_readiness.py --checker
  tools/check_release_readiness.py --root . --policy packaging/release-policy.v1.json
  --policy-schema schemas/release/release-policy.v1.schema.json --result-schema
  schemas/release/release-readiness-result.v1.schema.json --promotion-result-schema
  schemas/release/release-readiness-result.v1.1.schema.json --source-schema
  schemas/release/source-revision-manifest.v1.schema.json --source-tool
  tools/create_source_revision_manifest.py` to prove the documented design did not alter readiness
  behavior.
- Run `git diff --check`.
- Review `git diff --stat`, `git status --short`, and the complete diff.
- Verify the diff contains no workflow permission, dependency, public header, ABI, schema, Worker,
  MCP, or production-code change.

Full native, sanitizer, export, Worker, and MCP suites are not required for a documentation-only
slice because no executable input changed. Their latest M1.10 results remain historical evidence,
not newly executed results.

## Risks and mitigations

- Risk: treating a CI artifact or hash as proof of origin. Mitigation: explicitly separate
  transport, correlation, and authenticated verification.
- Risk: choosing a vendor-specific verifier without repository governance inputs. Mitigation: ADR
  records candidates but leaves the choice unresolved.
- Risk: claiming complete aggregation while MinGW has no hosted CI producer. Mitigation: exact
  three-profile aggregation remains blocked and the missing producer is named.
- Risk: widening CI permissions before verification exists. Mitigation: no workflow edit in this
  slice; future permission changes require separate review.
- Risk: design drift from the current checker. Mitigation: reference the existing v1.1 fields and
  digest contract and run the current readiness test suite.
- Rollback: documentation-only changes can be reverted as one isolated diff without runtime or ABI
  impact.

## Milestones

- [x] Recover the exact branch, revision, dirty state, constraints, M1.10 outcome, and current CI
  topology.
- [x] Record the authority decision boundary and candidate mechanisms in ADR 0002.
- [x] Align packaging/readiness and quality-gate documentation with the ADR.
- [x] Run policy/readiness tests and diff review.
- [x] Record Outcome and leave the repository nonpublishing with every trust-dependent gate blocked.

## Outcome

M1.11 completed as a documentation-only authority-design slice. ADR 0002 now separates artifact
transport and digest correlation from authenticated evidence, records the minimum future verifier
bindings, enumerates the required negative cases, and leaves mechanism selection blocked on seven
owner-supplied governance inputs. Packaging and release gates now state the same fail-closed
boundary and explicitly record the missing Windows MinGW CI producer. No checker, schema, workflow,
dependency, production source, public header, ABI, export, CLI, Worker, MCP, package, signing, or
release behavior changed.

Commands run from `D:\work\aibc_codex_bootstrap\product`:

- `git status --short --branch`, `git rev-parse --show-toplevel`, and `git rev-parse HEAD` confirmed
  branch `feat/m1-image-foundations`, repository root, revision
  `992261a16f3b58d990f0e60625e90c7373c806a3`, and only the pre-existing untracked `.codegraph/`
  directory before this slice.
- `codegraph status` reported an up-to-date 60-file graph; `codegraph explore "check_release_readiness
  promotion bundle manifest_set evidence trust PACKAGE_CONTENT_ATTESTATION_MISSING"` was used before
  reviewing the current readiness implementation and documents.
- `python -B tools/check_policy.py --root .` passed with
  `repository policy checks passed`.
- `python -B tools/test_check_policy.py --policy tools/check_policy.py` passed with exit 0.
- `python -B tools/test_check_release_readiness.py --checker tools/check_release_readiness.py --root
  . --policy packaging/release-policy.v1.json --policy-schema
  schemas/release/release-policy.v1.schema.json --result-schema
  schemas/release/release-readiness-result.v1.schema.json --promotion-result-schema
  schemas/release/release-readiness-result.v1.1.schema.json --source-schema
  schemas/release/source-revision-manifest.v1.schema.json --source-tool
  tools/create_source_revision_manifest.py` passed with exit 0.
- `git add -N -- docs/adr/0002-promotion-evidence-authority.md
  docs/plans/20260718-m1-11-evidence-authority.md` added intent-to-add metadata only so the two new
  documents were visible in the complete diff; no content was staged.
- `git diff --check` passed. `git diff --stat`, `git diff --name-status`, and the complete diff were
  reviewed after this Outcome update: four documentation files, 418 insertions and 2 replacements,
  with no executable or workflow file in the diff. A four-path whitelist check passed, and
  `git diff --cached --quiet` confirmed that intent-to-add did not stage file content.

Deviation: the first shorthand invocations of `tools/test_check_policy.py` and
`tools/test_check_release_readiness.py` omitted their required arguments and exited through
`argparse` with code 2. They were not counted as tests. The plan and commands above were corrected,
and both exact invocations then passed independently with exit 0.

Full native, sanitizer, export, Worker, and MCP suites were not rerun because this slice changes
documentation only. No remote CI was run. No implementation commit, push, tag, artifact upload,
signing operation, publication, or release was performed. `.codegraph/` remains untracked and is
excluded from the diff.

Remaining risks and blockers:

- no authenticated issuer, trust root, repository/workflow identity, protected release governance,
  verifier dependency, or key-custody policy is approved;
- no Windows MinGW hosted promotion producer exists in the current workflow;
- transport actions and any required permission changes have not been selected or pinned;
- all trust-dependent readiness blockers remain intentionally blocked; and
- the next implementation slice requires explicit approval of the seven non-secret inputs in ADR
  0002 and a new Execution Plan.

Follow-up requirement IDs: `M1.12-AUTHORITY-SELECTION`, `M1.12-MINGW-CI-PRODUCER`,
`M1.12-ATTESTED-AGGREGATION`, and `M1.12-VERIFIER-NEGATIVE-TESTS`.
