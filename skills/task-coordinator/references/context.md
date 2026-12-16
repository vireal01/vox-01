# Context and scope

Read for a new task, a new source or changed requirements.

1. Choose a stable task ID from the ticket or a short unique slug. Accept
   only a single path segment of letters, digits and hyphens. Check for an
   existing task before creating `tasks/<id>/` in the coordinating checkout.
   Keep the shared records there across implementation worktrees and include
   the task path in handoffs so another session can reopen it. Store these
   records as local working notes. An ignored directory can persist across
   local sessions but does not travel with a checkout.
2. Read the active milestone and relevant project sections routed by the root
   [AGENTS.md](../../../AGENTS.md). Find the affected entry points and verify
   the current code and configuration. If Git metadata exists, record the
   current branch, base revision if known, and pre-existing changes. Respect
   existing work. Select any branch or worktree policy during execution
   approval.
3. Read user-provided materials and any external source required for this
   task using available read access. Record which parts were inspected and
   their revision or date. If access or important details are missing, ask
   for the relevant content and mark the affected work blocked. Continue
   independent discovery. Report conflicting requirements or mismatches with
   implementation explicitly.
4. Save `Context.md` using the [context template](../assets/task-context.md).
   Keep source references, task-specific facts, assumptions, open questions
   and decisions. Link to project facts in their owning documents. On a
   clarification, add the source, resulting revision and impacted work.
   Preserve resolved questions and superseded decisions.
5. Link requirements to observable acceptance criteria in the scope section
   of `Plan.md`, identify excluded work and note what remains undecided. Route
   the proposal through scope approval in [SKILL.md](../SKILL.md).
