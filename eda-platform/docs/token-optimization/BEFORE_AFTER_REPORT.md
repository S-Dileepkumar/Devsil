# BEFORE / AFTER — token optimization (773M input/month baseline)

> Only measured numbers. No percentage claims until a post-change row
> exists. Baseline is the `usage_summary.py` run on the tracker as it stood
> 2026-12-08 before this mission's changes landed.

## BEFORE (2026-12-08, pre-change)

Source: `~/.claude/metrics/costs.jsonl` (210 rows, 76 sessions).

| Metric | Value |
|---|---|
| Sessions tracked | 76 |
| Top-5 per-session cumulative input snapshots | 32.15M / 23.19M / 19.56M / 19.29M / 17.36M |
| Auto-compactions in a ~3h window (2026-11-26) | 16 |
| `cache_read/write_tokens` nonzero rows | 0 / 210 |
| Sum of last-row `estimated_cost_usd` per session | $621.79 |
| Forced compaction window | 102,400 tokens (set) |

## AFTER (fill after ≥2 sessions post-change)

Run `python3 eda-platform/tools/usage_summary.py --record`, then:

| Metric | Before | After |
|---|---|---|
| Per-task cumulative input (one ctest+edit task) | — | — |
| Compactions in equivalent-length session | 16 / ~3h | — |
| cache_read nonzero? | 0 | — (expected to stay 0; gateway) |

## What changed between the two rows
1. Removed `CLAUDE_CODE_AUTO_COMPACT_WINDOW=102400` (backup
   `~/.claude/settings.json.bak-20261208`).
2. Session hygiene policy + `project_state/` resume files.
3. EDA tool-output filtering (`filter_eda_log.py`).

## Notes / not claimable
- Gateway cache fields are all-zero in the tracker; cache effect on
  billed input is **unobservable** here — no claim made.
- Per-model split unavailable (gateway routes all tiers to `auto`).
- Do not add a client-side cache or prompt-mutation layer to "improve"
  the numbers; that changes model semantics and risks double-counting.

## Validation protocol
- Same representative task (ctest run + one file edit) in a fresh
  `/clear`ed session before and after, run `usage_summary.py` around it.
- Only the two rows that bracket a change may be compared; otherwise the
  number is not a measurement.
