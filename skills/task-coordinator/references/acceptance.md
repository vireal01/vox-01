# Acceptance and delivery

Read when a worker returns a result or the integrated change is ready.

## Accept and integrate

Review the actual change against the approved requirement revision, write
boundaries and acceptance criteria. Check acknowledgements of any updated
requirements and distinguish executed checks from proposed ones. Accept the
part in the shared plan or return specific findings. For each accepted part,
transfer the verified interface, files or artifacts to dependent local plans.
If an accepted interface changes, pause affected successors and obtain their
acknowledgement of the corrected input before resuming.

The coordinator integrates the accepted parts, resolves overlaps within
scope, and runs the agreed checks on the integrated revision. Rerun affected
checks after fixes. Keep required checks open until evidence satisfies them.

## Choose verification by criterion

| Evidence category | Applicable checks |
| --- | --- |
| Software | Inspect changed behavior and run the existing relevant host C++ or Python test entry points. Discover commands from actual project configuration or task-approved tooling. For DSP, use repeatable inputs and check sample rate, duration, finite output, clipping and any required dry/wet or listening comparison. Record fixture and render settings when applicable. |
| Build | For firmware, activate the pinned SDK and follow the [README build steps](../../../README.md#configure-and-build), including `idf.py build`. For Python packaging, run the build defined for the affected package if one exists and the task calls for it. |
| Physical hardware | Use the [README device steps](../../../README.md#wire-flash-and-monitor) for connected ESP32-S3 bring-up. Confirm the intended board, serial port, wiring and any external equipment. Follow the agreed flash or measurement scope. Record the image or revision, board and setup, actual observations and any measurements. For playback, capture the timing or audio evidence required by the task. |

A successful target build or a flash command alone establishes neither
runtime behavior nor an analog measurement. Report missing tools, devices
or authorization as blocked, with the first unfinished check. If hardware
may already be connected, a read-only port listing can confirm availability.
Ask for the missing device or authorization when needed. Continue other
approved checks that can run independently.

## Deliver and update progress

Compare the final diff with scope and preserve unrelated changes. Carry out
only approved branch, commit, push and PR steps. Inspect existing commits,
remote state and any existing PR before repeating actions. For an agreed
GitHub PR, verify its URL, base and head revision against the approved
destination and published commit. With GitHub CLI available,
`gh pr view --json url,baseRefName,headRefName,headRefOid` reports those fields
for the current branch's PR. Attach or link evidence only if agreed and if the
destination supports it. If a required check runs after publication, record and
verify the result on that same revision before closing delivery.

Record accepted parts, commands and exit statuses, physical observations,
remaining checks and delivery status in the shared task plan. Only the
coordinator updates [docs/PLAN.md](../../../docs/PLAN.md) with the verified
milestone impact, blockers and next action. Close the task when its agreed
criteria and delivery are satisfied. Keep any blocked obligation and its next
step visible. Milestone advancement requires separate explicit approval.
