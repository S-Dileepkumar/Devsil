# DevSil — Project Instructions

Modular RTL-to-simulation EDA workbench. C++20. Apache 2.0. Never link GPLv2 Verilator
into DevSil binaries (external process boundary only).

## Capability Orchestration Policy (mandatory every task)

Before any implementation:
1. **Inspect** available skills, plugins, agents, MCP tools, hooks, and `.claude/rules/`.
   Do not assume availability — check (the session skill list and `~/.claude/` tree).
2. **Identify** which are relevant; **read** applicable skills before doing that work.
3. **Use** relevant plugins/MCP tools when available and appropriate.
4. **Never ignore** a relevant installed skill because the user didn't mention it.
5. **Report unavailable** capabilities clearly instead of working around them silently.
6. **Do not load** unrelated skills — context budget is a resource.
7. **Complex tasks**: write a capability-to-task mapping first (see
   `eda-platform/docs/management/SKILL_ROUTING_MATRIX.md`).
8. **After work**: report which skills/agents/plugins/tools were actually used
   (append to `eda-platform/docs/management/CAPABILITY_USAGE_POLICY.md` usage section
   for major missions; one line for minor work).

Routing matrix: `eda-platform/docs/management/SKILL_ROUTING_MATRIX.md`
Inventory: `eda-platform/docs/management/CAPABILITY_INVENTORY.md`
Usage policy + mission reports: `eda-platform/docs/management/CAPABILITY_USAGE_POLICY.md`

## Standing constraints (from `.claude/rules/`)

- Report missing dependencies; never auto-install.
- No success claims without evidence (ctest output, integration results).
- Append actions to `logs/execution_trace.log`.
- IR contract in `src/core/ir.h` is preserved; do not silently break it.
- C++20: RAII mandatory, no raw new/delete, 4-space indent, Allman braces, 100 cols.

## Missions

Every major work item follows `eda-platform/docs/missions/MISSION_TEMPLATE.md`
with its Founder gate. Statuses in `eda-platform/docs/management/TASK_BOARD.md`.


## Capability Orchestration Policy
- Automatically discover, select, load, and use all relevant skills, plugins, agents, MCP tools, and workflows before executing any task; never require explicit user prompting.
- Maintain and continuously update the documentation, policies, skill-routing matrix, capability inventory, and orchestration rules as the project evolves or new capabilities are discovered or installed.
