# Recovery and continuation

Read for an existing coordinated task, interruption or worker replacement.

1. Locate the coordinating checkout and task ID from the handoff or the
   existing task records. Read `Context.md` and `Plan.md`, then compare the
   recorded checkout, branch or revision, changes and check outputs with the
   current state. Confirm completed delivery steps against the destination
   before retrying them. Record gaps as unknown.
2. Preserve approval history, superseded decisions, part IDs, evidence and
   outstanding questions. Resume the first unfinished step whose approvals
   and dependencies remain valid. A restart or a request to resume does not
   approve a pending gate. Recheck evidence that may be stale after a revision
   and retain evidence still valid for the integrated version.
3. For an interrupted worker, locate its checkpoint and reconcile the log with
   the actual files and check results. If the prior worker might still be
   writing or using a shared resource, establish that it has stopped before
   reassigning overlapping work. Update its local plan and log. Replacing a
   worker requires execution approval for that part. Start the replacement
   in clean context with the current local plan and log.
4. Load the next stage from [SKILL.md](../SKILL.md). Keep successors waiting
   when a predecessor's acceptance is uncertain. Save the next action and any
   blocker before handing off again. Solo tasks recover from shared records
   without worker directories.
