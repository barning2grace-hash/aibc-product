# Execution Plan Template

Codex must create or update `docs/plans/<YYYYMMDD>-<slug>.md` for any multi-file or architectural task.

## Goal
What user-visible or contract-visible outcome is required?

## Non-goals
What is intentionally excluded?

## Inputs and authority
- Requirement IDs:
- Standards clauses:
- Architecture documents:
- Existing tests:
- Approved SDK/API documents:

## Constraints
- Clean-room:
- ABI:
- Security:
- Performance:
- Portability:
- Dependencies:

## Proposed design
Describe components, data flow, ownership, threading, failure behavior, and compatibility.

## File-level plan
List files to create/modify and why.

## Tests and evidence
List positive, negative, boundary, fuzz, ABI, integration, and performance checks.

## Risks and mitigations
Include uncertainty and rollback strategy.

## Milestones
Use checkboxes. Each milestone must leave the repository buildable.

## Outcome
After implementation, record:
- commands run;
- results;
- deviations from plan;
- remaining risks;
- follow-up requirement IDs.
