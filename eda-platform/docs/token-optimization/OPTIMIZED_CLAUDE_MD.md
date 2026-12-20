# OPTIMIZED CLAUDE.md (candidate)

> Candidate slimmed project CLAUDE.md. Adoption is optional (audit F6:
> CLAUDE.md is already small — savings are negligible; this version adds
> the tool-output policy and a `project_state/` pointer). Current file
> backed up as `CLAUDE.md.bak-20261208`.

```markdown
# DevSil — Project Instructions

Modular RTL-to-simulation EDA workbench. C++20. Apache 2.0. Never link
GPLv2 Verilator into DevSil binaries (external process boundary only).

## Standing constraints (from .claude/rules/ — read those files for detail)
- Missing dependency: REPORT + propose install plan, never auto-install.
- No success claims without evidence (ctest/integration output).
- Append one-line actions to logs/execution_trace.log.
- IR contract (src/core/ir.h) preserved; no silent breaks.

## Token discipline (new)
- EDA/build tool output goes through
  `python3 eda-platform/tools/filter_eda_log.py <log>` — never paste full
  logs into chat; cite the log path.
- One mission phase per session: /clear between unrelated tasks.
- Resume via project_state/PROJECT_STATE.md + DECISIONS.md, not by
  dragging in old transcripts.

## Missions
Major work follows eda-platform/docs/missions/MISSION_TEMPLATE.md with
Founder gate. Statuses: TASK_BOARD.md.
Capability routing: eda-platform/docs/management/SKILL_ROUTING_MATRIX.md;
append usage to CAPABILITY_USAGE_POLICY.md (one line for minor work).
```

Diff vs current: removes the ~700B Capability Orchestration Policy block
(folded to 2 lines — the matrix/inventory/usage files remain the source of
truth), removes the eda-platform/CLAUDE.md duplicate standards block
(keep it there), adds the 5-line token discipline section. Net ≈ -600B.
