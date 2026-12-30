# DevSil — Capability Inventory

Snapshot of the actual capability surfaces available to this project. Regenerate when the
environment changes. Marked items are verified from this session's harness + on-disk tree.

## Project-local (repo)

| Item | Type | Location |
|---|---|---|
| CLAUDE.md | project instructions | repo root |
| CAPABILITY_INVENTORY.md | doc | `eda-platform/docs/management/` |
| SKILL_ROUTING_MATRIX.md | doc | `eda-platform/docs/management/` |
| CAPABILITY_USAGE_POLICY.md | doc | `eda-platform/docs/management/` |
| MISSION_TEMPLATE.md | doc | `eda-platform/docs/missions/` |

Verified in this session: no project `.claude/` directory/rules/agents/skills and no
global `~/.claude/` files were present.

## Session skills

Available skills are supplied by the session harness; see its current skill list.
No coverage-specific skill or plugin was available in this session.

## MCP servers / tools (this session)

- GitHub MCP, Playwright, sandbox, and computer-use servers were available.
- No registered workflows were available.
- No `parallel_validation`, standalone code-review/CodeQL validation, or local secret-scanning
  tool was available in the session.

## Agents (subagent types)

Session agents include `explore`, `general-purpose`, `code-review`, `research`, and
`security-review`; the `code-review` agent was used for this session's coverage change.

## Not present / unverified (report, do not assume)

- CMake is not installed in the current environment; full CMake/CTest runs are unavailable.
- GUI tooling (Qt) — not installed; Phase F not started.
- Verilator — not installed; external-process boundary only (GPLv2).
- LLVM — not installed; `DEV_SIL_BACKEND_STUB` active.
