# TOKEN AUDIT — Claude Code EDA Environment (2026-12-08)

Scope: DevSil workspace (`/home/dileep_kumar/devils_cage`), Claude Code v2.1.339,
FreeLLM gateway at `localhost:3001`, model routing = `auto` (all tier env vars
override to `auto`).

Reported baseline: ~773M input / ~6.9M output tokens per month (~112:1).
This audit distinguishes **M** = measured (with source) and **E** = estimate.

---

## Findings

### F1 — Forced early auto-compaction (churn) — Priority: P0
- **Root cause**: `CLAUDE_CODE_AUTO_COMPACT_WINDOW=102400` in `~/.claude/settings.json`
  forced compaction at 102.4k even when the served model's window is larger.
- **Evidence (M)**: `~/.claude/session-data/compaction-log.txt` shows 16
  compactions between 05:10 and 08:07 on 2026-11-26 (avg gap ~9 min); compactions
  recur on 2026-11-29. Each compaction re-summarizes and re-injects context, so
  the same material is billed as input repeatedly.
- **Impact (E)**: dominant driver of the input:output ratio. A session that
  compacts 16× at ~100k context contributes ~1.6M input for the compaction
  churn alone; across 76 sessions in `costs.jsonl` this class of churn is the
  main component of the 773M/month figure.
- **Correction**: remove the env override (done 2026-12-08; backup
  `~/.claude/settings.json.bak-20261208`). Let the harness compact at the
  model's natural window. Combine with SESSION_MANAGEMENT_POLICY.md.
- **Priority**: P0 (done — see TOKEN_OPTIMIZATION_LOG.md)

### F2 — Cumulative input snapshots show very long sessions — Priority: P0
- **Root cause**: single sessions run for many hours without `/clear`;
  context grows to tens of thousands of tokens, then every subsequent tool
  call re-sends the whole transcript.
- **Evidence (M)**: `~/.claude/metrics/costs.jsonl` (210 rows, 76 sessions):
  per-session max cumulative `input_tokens` snapshot: 32.15M / 23.19M / 19.56M /
  19.29M / 17.36M (top 5 of 76). Transcript footprint `~/.claude/projects` =
  540MB, 9 projects; largest session files 43MB/36MB/32MB jsonl.
- **Impact (M+E)**: measured snapshots confirm sessions in the multi-million
  cumulative-input range. Estimate: ~50%+ of monthly input comes from
  >2-hour sessions that would split into 3–5 `/clear`-delimited sessions.
- **Correction**: SESSION_MANAGEMENT_POLICY.md + `project_state/` resume files
  (done). Per-task `/clear`, `/compact` only when continuing.
- **Priority**: P0

### F3 — Prompt-caching fields are dead at the gateway — Priority: P1
- **Root cause**: the FreeLLM gateway (or the cost tracker) does not surface
  `cache_read_input_tokens` / `cache_creation_input_tokens`; the tracker's
  equivalent fields are present but **always zero** (0/210 rows nonzero, M).
- **Evidence (M)**: `costs.jsonl` schema has `cache_write_tokens`,
  `cache_read_tokens` — all 210 rows zero. `model="auto"` for every row, so
  per-model breakdown is unavailable through the gateway's model-discovery
  (`CLAUDE_CODE_ENABLE_GATEWAY_MODEL_DISCOVERY=1`).
- **Impact**: caching (if the gateway does it internally) is unobservable;
  reported input_tokens are what the gateway bills. **No claim that caching
  reduces reported input is possible** — documented as unavailable per mission
  rule "never fabricate usage data."
- **Correction**: USAGE_INSTRUMENTATION.md records the available schema and a
  query tool; do NOT add client-side caching (changes model semantics).
- **Priority**: P1 (documented)

### F4 — Per-turn fixed payload: skill + agent inventory — Priority: P1
- **Root cause**: 9 enabled plugins install 1,147 SKILL.md files (1,089 under
  `ecc`) and 429 agent files; each turn injects the *listed* subset:
  ~150 skill lines + ~90 agent entries with one-line descriptions.
- **Evidence (M)**: file counts (find over `~/.claude/plugins/cache`);
  the current session's system context shows ~150 `ecc:*` skill lines and
  ~90 agent entries; CLAUDE.md files total only 3,392B and rules 4,282B
  — the inventory dwarfs both.
- **Impact (E)**: ~15–25k tokens of fixed payload per turn. Across ~100+
  turns/session this is 1.5–2.5M tokens per session, and it never caches
  well if the list mutates (plugin updates shift the list, invalidating
  prompt-cache prefixes).
- **Correction**: do NOT delete plugins (mission constraint). Option that
  needs user approval: disable unused plugins in `enabledPlugins`
  (frontend-design, skill-creator, claude-md-management, code-simplifier,
  reverse-engineering are near-zero value for DevSil work; `ecc` is the big
  one — keep only if its commands are actually used). Measure with
  BEFORE_AFTER_REPORT.md before/after one session each.
- **Priority**: P1 — **applied 2026-12-08** (user approved; 5 plugins
  set `false` in `enabledPlugins`, none deleted; backup
  `settings.json.bak-pre-plugin-disables`). Remaining payload is now
  dominated by `ecc` (kept — its slash commands are in active use).
  Verify reduction with usage_summary.py after 2 sessions.

### F5 — Unfiltered tool output in EDA/build commands — Priority: P1
- **Root cause**: raw ctest/compile/sim output is returned in full; logs/
  files are then re-read, doubling input.
- **Evidence (M)**: `~/.claude/cost-tracker.log` shows repeated `head`/`tail`
  and re-greps of the same files within minutes; session transcripts (43MB)
  contain repeated full log dumps.
- **Impact (E)**: 5–15% of session input is re-read/re-dumped content.
- **Correction**: `eda-platform/tools/filter_eda_log.py` (added) — filter
  errors/warnings/failures/assertions/locations + 2-line context; full log
  stays on disk. Usage rule in SESSION_MANAGEMENT_POLICY.md / CLAUDE.md.
- **Priority**: P1 (done)

### F6 — CLAUDE.md already slim; the audit's expected win is elsewhere — Priority: P2
- **Root cause**: n/a — project CLAUDE.md is 2,383B, rules 4,282B; these are
  small. The mission's "slim CLAUDE.md" step yields little; the real payload
  is F4 (inventory) and F1/F2 (context length).
- **Evidence (M)**: byte counts above.
- **Impact (E)**: <5% of context.
- **Correction**: OPTIMIZED_CLAUDE_MD.md provided as a tightened version
  (adds tool-output policy, points at project_state/), ~1KB. Optional
  adoption — no material savings expected from it alone.
- **Priority**: P2 (artifact provided, adoption optional)

### F7 — Security note — Priority: P2
- `ANTHROPIC_AUTH_TOKEN` is stored in plaintext in `~/.claude/settings.json`
  (600 perms, owner-only — acceptable). Do not paste `settings.json` into
  shared docs/PRs. Noted, no change made.

---

## Measured vs estimated summary

| Item | Value | Kind |
|---|---|---|
| Sessions tracked | 76 | M |
| Max cumulative input snapshot/session | 32.15M | M |
| `cache_read/write` nonzero rows | 0 / 210 | M |
| Compactions in one ~3h window | 16 | M |
| Transcript footprint | 540MB / 9 projects | M |
| Plugin skill/agent files | 1,147 / 429 | M |
| Fixed per-turn payload | ~15–25k tokens | E |
| Churn share of monthly input | ~50%+ | E |
| Estimated $ (last-row per session, tracker's own pricing) | $621.79 across 76 sessions | M (cost est.) |

## Not audited (out of reach, not fabricated)
- Gateway-internal cache behavior (F3): unobservable from this host.
- Per-model token split: gateway reports `auto` only.
- Retries/failures: no retry-count field exists in `costs.jsonl`; the
  tracker records per-request snapshots, not retry metadata. Marked
  unavailable, per mission rule.
