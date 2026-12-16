# Execution

Read after scope approval, before proposing or executing the delivery plan.

## Propose the execution revision

- Pick solo execution when work is tightly coupled or isolation adds no
  value. For delegation, give each part a stable ID, one write owner, explicit
  repository-relative write paths, inputs, outputs, dependencies and checks.
  Map approved requirements to parts and acceptance checks. Reserve shared
  interfaces, integration and shared documents for the coordinator, or
  explicitly sequence ownership changes.
- Discover native worker tools and their model and reasoning options at
  runtime using the client model list or current tool schema. In Codex, use
  `list_agent_models` when exposed and confirm which overrides the current
  spawn tool accepts. Prefer inherited settings when they meet the task.
  Record the recommendation, approved
  choice, parameters sent and values confirmed by the runtime separately.
  If model or reasoning is undisclosed, record that fact. If the agreed
  settings or clean-context mechanism are unavailable, get approval for a
  supported alternative or solo execution before proceeding.
- Agree which checkout to use and whether to create a branch or worktree,
  commit, push or open a PR. Record the destination, base and prerequisites
  where applicable. Local changes are sufficient unless scope adds delivery
  steps. Verify repository, refs, permissions and remote access before any
  agreed Git operation. Use no implicit fetch, push, fork or PR fallback.
- Agree checks and ownership of shared resources such as build directories,
  serial ports, connected instruments and measurement fixtures. Separate
  software, build and physical checks. Record resource dependencies and
  required user actions.

## Execute the approved revision

In solo mode, work and record checkpoints in the shared plan. Delegated mode
uses a [worker plan](../assets/subagent-plan.md) and [worker log](../assets/subagent-log.md)
under `tasks/<id>/subagent-<part-id>/`. Include the applicable requirements,
contract excerpts, file boundaries and approved checks in the assignment.
Give the worker the checkout path, part ID and direct paths to its plan and
log. Start a clean context using the supported native mechanism. The worker
reads those files first, then mandatory instructions and relevant source and
tests. Route missing inputs through the coordinator. Keep the parent chat,
shared task records and other workers' records outside the worker brief.

If an approved worktree is used, check that worktree's root instructions and
local skill before carrying out subsequent stages. Record which skill version
governs the task. If the skill is absent in an older worktree, use the recorded
copy from the coordinating checkout and keep any workspace-specific
instructions from the implementation tree in force.

Run independent parts concurrently only with disjoint write ownership and
available resources. Serialize use of shared checks or hardware. A successor
waits until its predecessor's output is accepted and its own local plan
contains that verified output, the source revision, checks and limitations.
Keep successors waiting while a predecessor is being revised. On a context
revision, obtain acknowledgement from affected workers before accepting their
results. Let unaffected work continue.
