# M1.13 Remote Governance and Attestation Validation

## Goal

Validate the M1.12 nonpublishing promotion-evidence workflow in its approved GitHub authority
boundary. The accepted result must prove that one manual run from protected `main` in
`barning2grace-hash/aibc-product` passed the `release` environment gate, produced the exact three
Release profile manifests from one commit and the active run attempt, attested the canonical
collection, and verified that same subject against the approved GitHub Actions identity.

This plan is created from local checkpoint
`e2a063dd1dafdaf3656433f58c2b66306b0ca872` on branch `feat/m1-image-foundations`. The commit is a
local source checkpoint, not remote evidence. The revision eligible for acceptance is the exact
`GITHUB_SHA` that eventually exists on protected `main`; it may differ if repository integration
creates a merge commit.

## Non-goals

- Do not publish a package, upload a release asset, create a GitHub Release, push a tag, deploy, or
  change a package registry.
- Do not configure a remote, push a branch, merge to `main`, alter GitHub settings, approve an
  environment, or trigger a workflow merely because this plan exists. Each external mutation
  requires explicit authorization and appropriate repository access.
- Do not accept local workflow tests, screenshots alone, artifact display names, logs, or
  caller-supplied hashes as attestation evidence.
- Do not reuse evidence from another repository, commit, workflow path, ref, run, or run attempt.
- Do not rerun only failed jobs. A failed or ambiguous run is abandoned and a fresh manual dispatch
  is required so every producer and the aggregator share one unambiguous attempt.
- Do not change the current readiness checker or clear
  `PACKAGE_CONTENT_ATTESTATION_MISSING` in this slice.
- Do not change the public C ABI, plugin ABI, export lists, runtime, CLI, Worker, MCP, schemas,
  production dependencies, image behavior, or any barcode algorithm.
- Do not address license approval, SBOM generation, independent reproducibility, Windows runtime
  redistribution, packaging publication, or product-version promotion here.

## Inputs and authority

Owner-approved authority inputs recorded on 2026-07-18:

- repository: `barning2grace-hash/aibc-product`;
- attestation authority: GitHub Actions artifact attestations;
- protected scope: branch `main` plus environment `release`;
- environment review: exactly one required approver;
- Windows MinGW producer: fixed and fail-closed;
- evidence strategy: same commit and active run attempt only; and
- workflow: `.github/workflows/promotion-evidence.yml` from `refs/heads/main`.

The user corrected the repository owner identity on 2026-07-18 after showing the repository, which
was initially private. The GitHub login and repository owner are `barning2grace-hash`; the email
address used to authenticate is not a repository namespace. This correction supersedes the earlier
`Barning/aibc-product` input and requires an exact workflow/schema/generator/test/document
migration before any remote delivery. The owner subsequently changed the repository to public,
resolving the observed plan-capability blocker without weakening the frozen governance policy.

Normative repository inputs:

- `AGENTS.md`, `PLANS.md`, `docs/SECURITY.md`, and `docs/QUALITY_GATES.md`;
- `docs/PACKAGING_AND_LICENSE_READINESS.md`;
- `docs/adr/0002-promotion-evidence-authority.md`;
- `docs/plans/20260718-m1-12-attested-promotion-collection.md`;
- `.github/workflows/promotion-evidence.yml`;
- `schemas/release/github-promotion-collection.v1.schema.json`;
- `tools/create_github_promotion_collection.py` and its negative tests; and
- GitHub repository, branch, environment, workflow-run, artifact, and attestation records observed
  at validation time.

The GitHub repository settings and workflow run are external facts. Repository files describe the
required policy but cannot prove that the settings are active.

GitHub's current official capability boundary is normative for this repository. Artifact
attestations in private or internal repositories require GitHub Enterprise Cloud, while the
selected public repository can use the required platform capabilities on the current plan. Public
visibility was confirmed through both the GitHub connector and GitHub CLI on 2026-07-18. Visibility
alone remains insufficient: live branch protection, environment rules, approval, and attestation
evidence must independently pass. Any later visibility change invalidates the capability audit and
requires a new review before acceptance.

## Constraints

- Clean-room: do not access prohibited barcode projects, identifiers, code, tests, tables, data, or
  structure. This task has no need for barcode reference material.
- Security:
  - use only the expected GitHub repository and immutable workflow/source identities;
  - never print, persist, or commit credentials, cookies, OIDC tokens, environment secrets, or
    approval-session data;
  - capture only the minimum governance metadata needed for review;
  - treat workflow logs, downloaded files, artifact metadata, and attestation predicate content as
    untrusted until independently checked;
  - require GitHub-hosted runners and fail on issuer, workflow, ref, digest, environment, profile,
    artifact, or attempt mismatch;
  - perform downloads without a shell interpolation path and store evidence outside the source
    tree; and
  - reject missing, expired, duplicate, partial, stale, or replayed evidence.
- Source integrity: the accepted main revision must contain the exact reviewed workflow and M1.12
  implementation. Any workflow or generator fix requires a new commit and a new manual run.
- Attempt integrity: producer job outputs, artifact IDs, collection fields, attestation subject,
  and verification result must all refer to the active run. Partial reruns are never accepted.
- Privacy: reviewer identity is recorded only as the minimum GitHub account/team identifier and
  decision metadata required by the governance audit. Do not copy unrelated profile or audit data.
- Portability: preserve separate facts for `linux-x86_64`, `windows-mingw-x86_64`, and
  `windows-msvc-x86_64`.
- Dependencies: do not add a native or MCP production dependency. Use only the pinned workflow
  actions and the hash-verified GitHub CLI version already reviewed in M1.12.
- Publication: a successful M1.13 result is validation evidence, not release authorization.

## Proposed design

### 1. Governance audit before execution

Before any workflow dispatch, inspect the live `barning2grace-hash/aibc-product` settings through
an authorized GitHub UI or API session and record a bounded audit result. The audit must confirm:

- repository identity and visibility/plan support for artifact attestations;
- `main` is protected and is the only ref eligible for this run;
- environment `release` exists and is restricted to protected branches;
- exactly one required reviewer is configured;
- self-review is disabled; and
- administrator bypass is disabled where the repository plan exposes that control.

The audit result is `PASSED`, `FAILED`, or `NOT_EVALUATED`; absence of a visible or queryable fact
never becomes `PASSED`. Secrets and authentication material are not evidence.

### 2. Controlled source delivery

Remote configuration, branch push, review, and integration are separate external mutations. When
explicitly authorized, deliver the local checkpoint through the repository's normal review path.
Before dispatch, record the resulting protected-main revision and verify that:

- it is an ancestor of or exactly contains the reviewed M1.12 checkpoint without unreviewed
  workflow changes;
- `.github/workflows/promotion-evidence.yml` is present at that revision;
- the workflow is still `workflow_dispatch` only and nonpublishing; and
- its immutable action pins and exact repository/ref/environment guards match the committed
  contract tests.

Do not accept a feature-branch run. The workflow and attestation identity are intentionally bound
to `refs/heads/main`.

### 3. One fresh manual run

Dispatch `promotion-evidence` once from `main`. Record the workflow run URL, numeric run ID, active
run attempt, event, ref, head SHA, workflow ref, actor, and job conclusions. The `attest` job must
remain pending until the configured `release` reviewer approves it.

If a producer, environment gate, aggregator, action, toolchain fence, download, attestation, or
verification step fails, mark that run `REJECTED`. Do not use `rerun failed jobs` or reuse its
artifacts. Diagnose in a separate reviewed change, then start a new `workflow_dispatch` run.

### 4. Evidence collection

Keep evidence outside the repository. For one accepted run collect:

- governance audit facts and their observation time;
- run URL, repository, workflow path/ref, event, source ref, head SHA, run ID, and run attempt;
- environment name, approval decision, reviewer identity, and approval time;
- all producer and aggregator job IDs, runner labels, conclusions, and attempt facts;
- the three immutable artifact IDs and server-reported SHA-256 digests;
- the three downloaded install manifests and their locally computed SHA-256 digests;
- the canonical promotion collection and its locally computed SHA-256 digest;
- the attestation bundle returned by the workflow;
- the complete JSON output from pinned `gh attestation verify`; and
- relevant failure-free workflow logs or stable URLs needed to reproduce the review.

Do not check generated evidence into the repository in this slice. Record hashes and external
locations in the Outcome without embedding secrets or large logs.

### 5. Independent validation

Validation is independent of the workflow's success badge. It must confirm:

- repository is exactly `barning2grace-hash/aibc-product`;
- source and signer digest equal the protected-main run's exact head SHA;
- source ref is `refs/heads/main` and signer workflow is exactly the approved workflow path;
- OIDC issuer is `https://token.actions.githubusercontent.com`;
- predicate type is `https://slsa.dev/provenance/v1`;
- the attestation was generated on a GitHub-hosted runner;
- the verified subject SHA-256 equals the received collection bytes;
- collection schema, product/version, repository, workflow ref, git ref, run ID, run attempt, and
  environment are exact;
- every producer run ID, run attempt, and revision equals the collection's active values;
- the profile set is exactly the three approved profiles with unique artifact IDs;
- artifact action digest, downloaded manifest digest, collection digest fields, readiness
  profile digest, manifest-set digest, policy-contract digest, source tree, and source-index digest
  agree; and
- no artifact or evidence item came from another run, attempt, ref, fork, workflow, or repository.

An ambiguous field, unavailable API fact, expired artifact, or verifier/network failure is
`REJECTED` or `NOT_EVALUATED`, never an inferred pass.

### 6. Acceptance state

The M1.13 Outcome uses one explicit state:

- `ACCEPTED`: governance audit and every independent validation above passed for one fresh run;
- `REJECTED`: an observed mismatch or failed required condition; or
- `NOT_EVALUATED`: the remote run or a required fact was unavailable.

Even `ACCEPTED` does not change the release-readiness checker, publish an artifact, or clear the
independent license, SBOM, reproducibility, runtime, signature, provenance, security, clean-room,
performance, and recovery gates. Consuming accepted evidence is a later separately planned change.

## File-level plan

Planning gate in this local slice:

- add this Execution Plan only;
- do not modify workflow, schema, generator, checker, policy, native code, MCP code, tests, or
  dependencies; and
- leave `.codegraph/` untracked.

Authorized remote validation slice:

- update only this plan's milestone state and Outcome with redacted governance/run evidence;
- if the remote workflow exposes an implementation defect, stop and create a separate plan and
  commit rather than editing a trusted workflow during evidence collection; and
- do not check generated bundles, manifests, logs, credentials, or downloaded artifacts into Git.

## Tests and evidence

Local planning gate:

- verify branch, HEAD, clean tracked worktree, absent remote, and `.codegraph/` isolation;
- verify this is the only new tracked-scope file;
- run `git diff --check` and review the complete plan diff; and
- run repository policy checks if this plan changes a policy-scanned path.

Future remote validation:

- governance settings audit with explicit pass/fail/not-evaluated fields;
- exact main revision and workflow-content comparison;
- fresh manual workflow run with three successful producers and one approved successful
  aggregator;
- collection JSON Schema validation;
- independent SHA-256 recomputation for all received subjects;
- pinned `gh attestation verify` with repository, signer workflow/digest, source digest/ref,
  predicate type, OIDC issuer, hosted-runner denial, and exact bundle constraints;
- current-attempt, duplicate/missing/extra profile, stale run, wrong
  commit/ref/workflow/repository, wrong issuer/runner, and subject-digest negative checks; and
- final evidence inventory and full Outcome review.

## Risks and mitigations

- Risk: GitHub settings are inaccessible or plan-limited. Mitigation: record `NOT_EVALUATED` and
  stop; never infer protection from workflow behavior.
- Risk: repository visibility changes or the selected plan loses an attestation or required-reviewer
  capability. Mitigation: re-audit visibility and live governance before dispatch; do not weaken the
  environment gate or substitute self-declared evidence. Visibility or authority changes require
  owner approval and a new review of ADR 0002.
- Risk: merging changes the checkpoint SHA. Mitigation: bind acceptance to the exact protected-main
  `GITHUB_SHA` and separately prove it contains the reviewed M1.12 content.
- Risk: a partial rerun mixes producer attempts. Mitigation: never accept failed-job reruns; the
  collection generator also rejects stored producer context that differs from the active attempt.
- Risk: hosted runner or preinstalled MinGW drift. Mitigation: the pinned OS label and version/path
  fence fail closed; any toolchain update requires a new reviewed commit and fresh run.
- Risk: workflow success is mistaken for independent verification. Mitigation: download the exact
  subject and bundle and repeat identity/digest verification outside the run.
- Risk: environment approval is present but governance is weaker than required. Mitigation: audit
  live environment rules before dispatch and retain the minimal approval record.
- Risk: evidence expires after seven days. Mitigation: collect and verify immediately, record exact
  hashes, and reject incomplete later reconstruction.
- Risk: evidence collection leaks authentication or personal data. Mitigation: never collect
  tokens/cookies/secrets and minimize reviewer metadata.
- Rollback: this planning gate is one documentation file. Remote validation performs no product or
  publication mutation; rejected runs are abandoned rather than repaired in place.

## Milestones

- [x] Freeze the M1.13 remote-governance and evidence-acceptance contract locally.
- [x] Confirm the authenticated GitHub CLI session and the locally configured target remote.
- [x] Migrate every repository identity contract to `barning2grace-hash/aibc-product`, update
  `origin`, and verify the live private repository.
- [x] Evaluate private artifact-attestation, branch-protection, and required-reviewer capability;
  the current repository does not meet the frozen governance requirement.
- [x] Resolve the plan-capability blocker through the owner-approved change to public visibility;
  connector and CLI inspection confirm the repository is Public and ruleset APIs are available.
- [x] Obtain explicit authorization for environment governance, remote initialization, protected
  `main`, and draft-PR delivery.
- [x] Audit protected `main` and `release` environment governance.
- [x] Bind the eleven stable ordinary CI contexts to protected `main` with strict up-to-date
  enforcement while preserving the independent review gate.
- [ ] Obtain a distinct dispatch actor and explicit authorization for the manual promotion run.
- [ ] Deliver the reviewed M1.12 content through the repository's approved integration path.
- [ ] Run one fresh protected-main `promotion-evidence` workflow and obtain approval.
- [ ] Collect exact current-run/current-attempt artifacts, collection, bundle, and verification.
- [ ] Independently validate governance, identity, digest, profile, and attempt bindings.
- [ ] Record `ACCEPTED`, `REJECTED`, or `NOT_EVALUATED` in Outcome and review the final diff.

## Outcome

Planning gate completed locally on 2026-07-18 from checkpoint
`e2a063dd1dafdaf3656433f58c2b66306b0ca872`. The repository is on
`feat/m1-image-foundations`. The only pre-existing untracked path was `.codegraph/`; this plan is
the only additional local file.

After the user authenticated and configured the remote, the read-only audit observed:

- `gh auth status` reported an active GitHub.com HTTPS session;
- local `origin` is `https://github.com/Barning/aibc-product.git` with no embedded credential;
- the GitHub App repository lookup returned HTTP 404;
- `gh repo view Barning/aibc-product` could not resolve the repository;
- `gh api repos/Barning/aibc-product` returned HTTP 404; and
- `git ls-remote --symref origin HEAD` failed with `Repository not found`.

The `Barning` account exists, but `aibc-product` is not public and is not visible to the currently
authenticated account. This does not distinguish a repository that has not been created from a
private repository for which access has not been granted. No repository, setting, credential,
branch, workflow run, artifact, attestation, tag, release, deployment, or publication was created
or changed by this audit. No fetch or push succeeded.

After the owner reported that the private repository had been created, the follow-up read-only
checks still returned HTTP 404 through both GitHub App and GitHub CLI, `git ls-remote` still
reported `Repository not found`, and `GET /user/repository_invitations` returned no pending
invitation for the authenticated account. Repository identity, visibility, permissions, branch,
environment, and plan capability therefore remain unverified.

The user then corrected the repository owner identity to
`barning2grace-hash/aibc-product`. The repository identity migration updated the workflow guards
and verifier identity, collection Schema and generator, contract tests, ADR, packaging boundary,
M1.12 plan, this plan, and the credential-free `origin` URL. Connector and CLI inspection now
confirm that the repository exists, is Private, is empty, and grants the authenticated account
Admin/Push/Pull access. `git fetch origin --prune` succeeded and returned no refs; no push
occurred. The repository has no environment and no protected `main` branch because it has no refs.

Capability inspection found GitHub Actions enabled, but both the ruleset and branch-protection APIs
returned HTTP 403 with `Upgrade to GitHub Pro or make this repository public to enable this
feature`. GitHub's official capability contract separately requires Enterprise Cloud for artifact
attestations in private repositories and does not provide required reviewers for private
repositories on Free, Pro, or Team. The selected private repository therefore cannot currently
satisfy the frozen M1.12/M1.13 authority boundary.

The owner then changed `barning2grace-hash/aibc-product` to Public. A fresh read-only audit through
the GitHub connector and GitHub CLI confirmed Public visibility and administrator access. The
rulesets API now succeeds and returns an empty set, GitHub Actions is enabled, and the environments
API succeeds and returns no environments. `git ls-remote --symref origin HEAD` still returns no
refs. The `main` branch-protection endpoint returns `Branch not found`, which is expected for the
empty repository and is not a capability denial. No repository setting, branch, workflow, artifact,
attestation, release, tag, or deployment was created or changed by this audit.

After the owner created the `release` environment, a second read-only audit confirmed exactly one
required reviewer, `barning2grace-hash`, with `prevent_self_review=true`. The environment does not
yet meet the frozen governance contract: `can_admins_bypass=true`, and
`deployment_branch_policy=null` does not restrict deployments to protected branches. Because the
repository is still empty, no protected `main` branch exists. The same account cannot approve a
run it initiated while self-review prevention is enabled, so an accepted run also requires a
different authorized dispatch actor. No remote setting was changed by this audit.

With explicit authorization to continue, the environment was updated through the GitHub API while
preserving its sole reviewer. The post-write response and an independent read confirmed
`can_admins_bypass=false`, `prevent_self_review=true`, reviewer `barning2grace-hash`, and
`deployment_branch_policy={protected_branches:true,custom_branch_policies:false}`. The `release`
environment policy now matches the frozen contract. Protected `main` and a distinct dispatch actor
remain required before a workflow run can be accepted.

The reviewed identity migration and this plan were committed as
`02bc643ba0bab73d402c9a1d0a01583c3167f2be` with subject
`ci: bind promotion evidence to public repository`. Local `main` at the immutable M0 checkpoint
`19cb05625059d25d66cedc210f8b789cb27e4bdc` and `feat/m1-image-foundations` at `02bc643` were then
pushed without force. Classic `main` protection now applies to administrators, requires one PR
approval and last-push approval, dismisses stale approvals, requires linear history and resolved
conversations, and disallows force pushes and deletion. Draft PR #1 targets `main`; it remains
unmerged and no tag, release, package, deployment, or manual promotion dispatch occurred.

The first feature-branch push exposed a service-side workflow validation defect before any job
started. Run `29650282049` had event `push`, zero jobs, no logs, and one GitHub annotation reporting
that `${{ runner.temp }}` was unavailable in ten job-level `env` expressions. This was validation
of the newly discovered workflow, not an accepted promotion attempt. The focused correction moves
temporary-path binding into each job's first runner step through `GITHUB_ENV`, retains
`${{ runner.temp }}` only in supported step inputs, and adds a mutation test that rejects runner
context in job-level environment blocks. The failed run will not be rerun; the correction requires
a new commit and fresh ordinary CI validation.

The workflow correction was committed at `ce4cce3dbc0478786a1932f7fa711f6ab022d7a9` and pushed as
a new head. GitHub accepted the workflow definition: no `promotion-evidence` run was created for
that push, while the expected `native` and `policy-mcp` push/PR runs were created. Both policy runs
passed. Native Linux GCC/Clang Debug/Release, GCC/Clang ASan+UBSan, and the Clang fuzz corpus passed;
only Windows MSVC Debug and Release failed, each in the same two tests. `integration_cli_schema`
received a nonzero result from its first capabilities command, and `policy_release_readiness`
reported `UNSAFE_POLICY_PATH` for a controlled temporary policy file.

Source review found two Windows path-representation hazards without weakening any production
guard. The CLI test passed CMake's lexical target paths to a host that intentionally accepts only
canonical plugin paths. The readiness checker compared a previously resolved repository root with
an absolute-but-unresolved policy path before applying its existing file checks. The local
correction resolves the controlled CLI/plugin/schema test paths with `strict=True`, validates and
resolves the policy through the existing `checked_existing_path` fail-closed helper before the
root-relative check, and adds structured assertion context. Local MSVC Debug and Release reruns of
both failing tests passed. The correction requires a new commit and fresh ordinary CI; failed runs
are not rerun.

Local identity-migration validation passed:

- the dependency-free promotion collection/schema suite;
- the promotion-workflow contract and mutation suite;
- MSVC Release CTest for the two changed release-policy tests, 2/2;
- MinGW Release CTest for the same tests, 2/2;
- repository policy checks;
- fixed Prettier 3.6.2 checks for the workflow and collection Schema;
- an explicit executable-contract scan proving the stale repository identity is absent; and
- final whitespace, line-length, status, and complete-diff review.

No native runtime, ABI, Worker, MCP, dependency, or algorithm changed, so the previously completed
full native, sanitizer, export, and MCP results remain applicable and were not needlessly repeated
for this identity-only migration.

Remote governance and attestation acceptance remain `NOT_EVALUATED`. Repository identity and
access and public-plan capability are resolved, and the `release` reviewer/self-review settings are
fully configured. Protected `main` now exists at the M0 checkpoint, and Draft PR #1 carries the M1
changes. The sole reviewer cannot approve either its own PR or a run initiated by the same account
while self-review prevention is active. The ordinary Windows path correction now passes on the
exact M1 head, but the promotion workflow must not be dispatched until the PR is independently
approved and integrated and a distinct dispatch actor is available. Until all remaining milestones
pass, M1.12 remains a locally verified mechanism rather than accepted remote evidence, and the
release-readiness blockers remain unchanged.

On 2026-07-29, the owner explicitly deferred human review and authorized continued work that does
not bypass the frozen governance boundary. A fresh audit confirmed:

- Draft PR #1 remains open, mergeable, blocked by review, and points from
  `feat/m1-image-foundations` at
  `c50a5d0f1a6b99370ff14acd7a3363ca18fa334b` to protected `main`;
- Draft PR #2 remains open and mergeable and points from
  `agent/m2-plugin-package-readiness` at
  `00bcdab0fbee0204ff674664e7faeba9582a534c` to `feat/m1-image-foundations`;
- the exact M1 and M2 heads each have successful GitHub Actions check runs for
  `Linux GCC Debug`, `Linux GCC Release`, `Linux Clang Debug`, `Linux Clang Release`,
  `Windows MSVC Debug`, `Windows MSVC Release`, `GCC ASan+UBSan`, `Clang ASan+UBSan`,
  `Clang fuzz smoke corpus`, `policy`, and `mcp`; and
- protected `main` still enforced administrators, one approval, last-push approval, stale-review
  dismissal, conversation resolution, linear history, and force-push/deletion denial, but did not
  yet require the successful ordinary CI contexts.

The stable context set was then added to classic `main` protection with `strict=true`. The first
status-check-only `PATCH` returned HTTP 404 because status-check protection was not yet enabled.
Two complete-protection attempts returned HTTP 422 before mutation: one supplied both mutually
exclusive context representations, and one supplied organization-only dismissal restrictions to a
user-owned repository. The accepted complete-protection update used the eleven exact context names
and omitted those unsupported fields. An independent `GET` readback confirmed the exact eleven
contexts, strict up-to-date enforcement, and preservation of every pre-existing approval and branch
protection field listed above.

No PR was marked ready, approved, or merged. No workflow was manually dispatched, no environment
approval was submitted, and no tag, release, package, deployment, attestation, or publication was
created. Human-review deferral therefore leaves remote attestation acceptance `NOT_EVALUATED`; it
does not convert missing independent approval or protected-main evidence into a pass.
