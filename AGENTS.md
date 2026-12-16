# Working on VOX-01

## Load context as needed

Start with the user request and this file. For implementation or milestone
work, read the active milestone and next action in [PLAN.md](docs/PLAN.md).
Open only the sections and source files needed for the task.

| Question | Authoritative source |
| --- | --- |
| What rules and workflow apply? | This file |
| What is approved, verified or blocked? | [PLAN.md](docs/PLAN.md) |
| What should a musician experience? | [CONCEPT.md](docs/CONCEPT.md) |
| How do components, hardware and data contracts fit together? | [ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| How do I set up, build, flash or test? | [README.md](README.md) |
| What does the implementation do today? | The relevant source, configuration and observed results |

Use the architecture's current source map to find implementation entry points.
Follow dependencies only as far as the change requires.

## Choose a workflow

- **Lightweight** is the default for small, bounded changes with one owner.
  Work directly through the steps below.
- **Coordinated** applies when the user requests approval gates or resumes an
  existing coordinated task, or when work has separate owners and dependent
  outputs that need managed integration. Open
  [task-coordinator](skills/task-coordinator/SKILL.md) and follow its stage
  routing. Apply both approval gates even when the coordinator works solo.
  Keep local task records under the ignored `tasks/` directory.
- A delegated worker starts with its assignment and log, plus mandatory
  instructions and relevant code. Request additional context from the
  coordinator.

1. Confirm the requested change fits the active milestone or has explicit
   approval to change milestones. Inspect the affected code and configuration.
2. Make the smallest change that satisfies the task and preserves unrelated
   behavior. Amend the owning document if a requirement, architecture decision
   or operating procedure changes.
3. Build the affected targets and run checks appropriate to the change.
   Record the exact command and outcome. Verify existing behavior before
   marking acceptance criteria complete. Record host, target build and
   on-device results separately.
4. After every implementation task, the coordinator reconciles
   [PLAN.md](docs/PLAN.md) with current acceptance status, evidence, blockers
   and next action, including when verification is blocked. In lightweight
   work the primary agent is the coordinator. Only the coordinator writes
   global progress.

## Hard rules

- Obtain explicit user approval before advancing to a future milestone,
  including when all current acceptance criteria pass.
- Use native ESP-IDF, C++ and FreeRTOS for firmware. Keep board settings
  separate from application logic. Confirm pin changes against the module
  documentation and the board schematic.
- Keep generated build/config output, local machine paths, credentials,
  model weights and large generated audio out of version control. Document
  dependency and asset setup and check licenses before distribution.
- Report verification at the level actually performed. A host check does
  not satisfy a target build or hardware acceptance criterion.
- Keep each fact in its owning document and link to it from other files.
  Record technical decisions in the architecture. Introduce a separate
  decision record, skill, specialized agent or additional documentation
  only when a concrete workflow warrants it. Avoid speculative scaffolding.
