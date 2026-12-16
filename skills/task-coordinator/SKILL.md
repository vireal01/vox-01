---
name: task-coordinator
description: Coordinate VOX-01 work through explicit scope and execution approvals, durable Markdown plans, and coordinator-owned integration. Use for requested coordination, resuming a coordinated task, or work with separate owners and dependent outputs. Handle small, self-contained changes through the lightweight workflow in AGENTS.md.
---

# Coordinate a VOX-01 task

Adapted from the [upstream task-coordinator](https://github.com/vireal01/vmtr/tree/c5a68ee54779f76b18cce385bd47dacd5c38a0f6/.agents/skills/task-coordinator).
The primary agent is the coordinator, including when executing alone. Read the
root [AGENTS.md](../../AGENTS.md) for project context routing and milestone
rules. The coordinator alone edits the shared task records and global
[docs/PLAN.md](../../docs/PLAN.md). Keep task details in the task records.
Use the global plan for milestone evidence, blockers and next action.

## Stages

1. **Context and scope approval.** For a new task, read
   [context.md](references/context.md). Prepare `Context.md` and the scope and
   acceptance sections of `Plan.md` using the [plan template](assets/task-plan.md).
   Present the scope and wait for explicit approval of that revision. Defer
   owner assignment, model selection and implementation. A plan-only request
   ends with the proposal or the recorded scope decision if already supplied.
2. **Execution approval.** After scope approval, read
   [execution.md](references/execution.md). Propose solo work or delegation,
   ownership, dependencies, verification and delivery. Record the user's
   explicit approval of the execution revision before creating worker
   assignments, launching workers or changing implementation files. Scope
   approval alone authorizes none of these. An approved milestone change
   must be explicit.
3. **Execute and accept.** Follow the approved execution plan. Read
   [acceptance.md](references/acceptance.md) when a result arrives or the
   integrated change is ready. Integrate and verify as coordinator. Carry out
   only the agreed delivery steps and reconcile global progress with the
   resulting evidence.

For an existing task, interruption or worker replacement, start with
[recovery.md](references/recovery.md) and continue at the first unfinished
step. For changed requirements, reopen the context reference. Changes to
approved scope reopen the first gate for the affected work. Changes to the
execution proposal reopen the second. Preserve approvals for unaffected work.

Read only the reference for the current stage and open its templates when
creating or repairing the corresponding files. A template supplies structure.
Record approvals from actual user decisions, with a revision and a source.
