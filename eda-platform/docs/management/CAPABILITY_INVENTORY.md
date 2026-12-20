# DevSil — Capability Inventory

Snapshot of the actual capability surfaces available to this project. Regenerate when the
environment changes. Marked items are verified from this session's harness + on-disk tree.

## Project-local (repo)

| Item | Type | Location |
|---|---|---|
| cpp-standards.md | rule | `.claude/rules/` |
| general.md | rule | `.claude/rules/` |
| code-reviewer | agent | `.claude/agents/` |
| code-debugger | agent | `.claude/agents/` |
| invent-technique | project skill | `.claude/skills/invent-technique/` |
| CLAUDE.md | project instructions | repo root |
| CAPABILITY_INVENTORY.md | doc | `eda-platform/docs/management/` |
| SKILL_ROUTING_MATRIX.md | doc | `eda-platform/docs/management/` |
| CAPABILITY_USAGE_POLICY.md | doc | `eda-platform/docs/management/` |
| MISSION_TEMPLATE.md | doc | `eda-platform/docs/missions/` |

## Session skills (plugins available this session — verify before relying)

Superpowers: brainstorming, writing-plans, test-driven-development, systematic-debugging,
verification-before-completion, dispatching-parallel-agents, receiving/requesting-code-review,
finishing-a-development-branch, subagent-driven-development, using-git-worktrees.
ECC: cpp-review, cpp-build, cpp-test, orch-*, code-review, security-review, feature-dev, plus
many other `ecc:*` skills.
Builtin: security-review, simplify, loop, run, init, plugin-authoring, update-config, keybindings-help,
code-review, workflow-authoring, claude-api, dataviz.

## MCP servers / tools (this session)

- chrome-devtools (browser automation — for GUI/E2E later)
- ECC chrome-devtools plugin

## Agents (subagent types)

`claude`, `general-purpose`, `Explore`, `Plan`, `code-reviewer`, `code-debugger`,
`claude-code-guide`, and `ecc:*` reviewers (cpp-reviewer, etc.).

## Not present / unverified (report, do not assume)

- GUI tooling (Qt) — not installed; Phase F not started.
- Verilator — not installed; external-process boundary only (GPLv2).
- LLVM — not installed; `DEV_SIL_BACKEND_STUB` active.
- No global `~/.claude` config was modified this session.
