# Mission T-006 — 14-role org as project-local agent definitions

Purpose: mission record per MISSION_TEMPLATE.md for T-006 (§6 of the EDA project document).

- **Objective:** Turn the planned 14-role engineering organization into concrete
  project-local agent definitions in `.claude/agents/`, so every major mission can
  be staffed with a named role instead of ad-hoc main-thread work.
- **Requirements (IDs):** INF-005 (org/tooling readiness, §11). No product-level
  requirement — this is an engineering-organization deliverable.
- **Scope:** 14 agent definition files under `.claude/agents/`, plus
  `TEAM_STATUS.md` update and TASK_BOARD T-006 → COMPLETED.
- **Out of scope:** T-007 (native SimEngine), LLVM install (T-004 gate), any
  product/simulation code. No agent is spawned by this mission — only defined.
- **Architecture constraints:**
  - Agents must follow the same frontmatter shape as the existing
    `code-reviewer.md` / `code-debugger.md` (`name`, `description`, plus
    purpose / behaviour / files-governed sections).
  - `code-reviewer` and `code-debugger` already exist — do not duplicate them;
    the 14 roles include an "Independent Code Reviewer" that maps to the existing
    `code-reviewer` agent (add a role-alias note in that file instead of a new one).
  - Every agent file must name its file-boundary scope, per the TASK_BOARD
    one-worker-per-row rule.
  - GPL boundary: agents that touch `src/runtime/` or Verilator semantics are
    explicitly instructed in-file that Verilator is an external process only.
- **Assigned workers:** Architect (main session). Ownership: `.claude/agents/` only,
  plus the two management docs above.
- **Task breakdown:**
  1. Draft the 14 agent files (below).
  2. Add role-alias note to `code-reviewer.md`.
  3. Update `TEAM_STATUS.md` "14-role" section from PLANNED to CREATED.
  4. TASK_BOARD T-006 → COMPLETED with date + last update.
  5. Append execution trace + usage report.
- **File ownership:** `.claude/agents/*.md`, `eda-platform/docs/management/TEAM_STATUS.md`,
  `eda-platform/docs/management/TASK_BOARD.md`, `eda-platform/docs/missions/MISSION_T-006.md`.
- **Dependencies:** none (pure docs/agents). Sequential position: after T-005, before T-007.
- **Implementation plan:** As per task breakdown; one file per agent, each ≤ ~30 lines.
- **Test plan:** Structural check only: every file has `name:` + `description:`
  frontmatter matching its filename; all 14 roles from TEAM_STATUS §6 are covered
  (13 new files + 1 alias into existing `code-reviewer`).
- **Validation evidence:** `ls .claude/agents/` shows 15 files; grep each file for
  `name:` + `description:`; TEAM_STATUS row flipped to CREATED.
- **Independent review:** `code-reviewer` agent pass over the agent files (self-review
  note: docs, not C++ — review is for structural/consistency issues only).
- **Integration:** TASK_BOARD + TEAM_STATUS updated same commit as the agent files.
- **Known limitations:** Agents are definitions, not running workers; no telemetry
  exists yet (TEAM_STATUS "Live agents: None" stays true until an agent is spawned).
- **Deliverables:** 14 agent files + alias note + management-doc updates.

## The 14 roles (from TEAM_STATUS §6)

| # | Role | New agent file | Notes |
|---|---|---|---|
| 1 | EDA Chief Architect | `eda-chief-architect.md` | ADRs, system architecture |
| 2 | Product & Requirements Engineer | `product-requirements-engineer.md` | PRDs, requirement IDs |
| 3 | RTL/SV Architect | `rtl-sv-architect.md` | `.sv` specimens, design specs |
| 4 | HDL Compiler & Parser Engineer | `hdl-compiler-engineer.md` | Slang adapter |
| 5 | Elaboration & Design DB Engineer | `elaboration-engineer.md` | IR (`src/core/ir.h` — contract-preserving) |
| 6 | Simulation Engine Engineer | `sim-engineer.md` | `src/runtime/` |
| 7 | UVM & Verification Engineer | `uvm-verification-engineer.md` | Deferred (no UVM in MVP) — stub agent |
| 8 | Synthesis & Optimization Engineer | `synthesis-engineer.md` | Deferred — stub agent |
| 9 | Timing & PD Engineer | `timing-pd-engineer.md` | Deferred — stub agent |
| 10 | GUI & Visualization Engineer | `gui-visualization-engineer.md` | Post-MVP — stub agent |
| 11 | Build & Infrastructure Engineer | `build-infrastructure-engineer.md` | CMake, third_party |
| 12 | QA & Regression Engineer | `qa-regression-engineer.md` | ctest, integration_check |
| 13 | Independent Code Reviewer | — alias into existing `code-reviewer.md` | role-alias note |
| 14 | Integration & Release Manager | `integration-release-manager.md` | VCD sanity, release gates |

Deferred/stub agents (7–10) get a one-paragraph definition stating the phase they
become active in, so the org is complete without pretending the capability exists.

- **Founder approval gate:** GATE 2 (org plan approved; agent files are the
  artifact). Evidence requested at approval: file listing above, sample agent file
  (e.g. `sim-engineer.md`), and the alias decision on role 13.
