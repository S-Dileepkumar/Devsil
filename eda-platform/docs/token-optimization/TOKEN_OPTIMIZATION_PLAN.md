# TOKEN OPTIMIZATION PLAN — 773M input tokens/month

Baseline (M): 76 sessions in `~/.claude/metrics/costs.jsonl`; top session
cumulative input 32.15M; 16 auto-compactions in one ~3h window (forced by
`CLAUDE_CODE_AUTO_COMPACT_WINDOW=102400`); cache fields 0/210 rows.

## Plan

| # | Action | Finding | Status |
|---|---|---|---|
| 1 | Remove forced 102.4k compaction window → model-native compaction | F1 | **done** 2026-12-08 (backup: `~/.claude/settings.json.bak-20261208`) |
| 2 | Session hygiene: one task per session; `/clear` between; resume via `project_state/` | F2 | **done** — SESSION_MANAGEMENT_POLICY.md + project_state/ files |
| 3 | Filtered tool output (`filter_eda_log.py`) for compile/sim/ctest/logs | F5 | **done** — tool written; usage rule in policy + candidate CLAUDE.md |
| 4 | Document cache-field unavailability; no client-side caching; no fabricated numbers | F3 | **done** — USAGE_INSTRUMENTATION.md |
| 5 | Candidate slim CLAUDE.md | F6 | **artifact ready**, adoption optional (~-600B only) |
| 6 | Disable unused plugins in `enabledPlugins` (frontend-design, skill-creator, claude-md-management, code-simplifier, reverse-engineering) | F4 | **done** 2026-12-08 (user approved; 5 plugins set false, no deletion; backup `~/.claude/settings.json.bak-pre-plugin-disables`); measure with usage_summary.py after 2 sessions |
| 7 | Baseline/after measurement run (one representative task) | validation | **pending** — run `python3 eda-platform/tools/usage_summary.py --record` after 2 sessions post-change |

## Explicitly not doing
- No client-side prompt caching or prompt mutation.
- No plugin deletion (mission constraint); disabling = approval-gated.
- No changes to gateway (`localhost:3001`) config or credentials.
- No percentage savings claims until BEFORE_AFTER_REPORT.md has two
  measured rows bracketing a change.
