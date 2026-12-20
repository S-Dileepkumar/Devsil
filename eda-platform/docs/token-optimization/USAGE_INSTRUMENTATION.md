# USAGE INSTRUMENTATION — what is real, what is unavailable

Data source (M = measured, present on this host):
`~/.claude/metrics/costs.jsonl` — 210 rows, 76 sessions, appended by the
ECC cost-tracker after each API call.

## Record schema (per line, actual fields)
```
timestamp          ISO-8601 UTC
session_id         uuid
transcript_path    ~/.claude/projects/<project>/<session_id>.jsonl
model              "auto"  (gateway-discovered; per-model NOT surfaced)
input_tokens       cumulative context size for the request (snapshot, NOT additive across rows)
output_tokens      cumulative output for the session up to this row
cache_write_tokens always 0 in current data (210/210)
cache_read_tokens  always 0 in current data (210/210)
estimated_cost_usd tracker's own price estimate (not gateway billing)
```

## What is available vs unavailable
| Field asked by mission | Status |
|---|---|
| input_tokens | available (cumulative snapshot) |
| output_tokens | available (cumulative) |
| cache_creation_input_tokens | **unavailable** — gateway does not surface; field exists but always 0 |
| cache_read_input_tokens | **unavailable** — same |
| per-model breakdown | **unavailable** — gateway routes all tiers to `auto` |
| per-provider breakdown | n/a — single gateway (localhost:3001) |
| success/failure per call | **unavailable** — tracker records request snapshots only, not error/retry metadata |
| retry count | **unavailable** — no field exists |

No client-side instrumentation was added (adding a proxy or hook that
recounts tokens would risk double-counting and, if it injected prompt
mutations, changing model semantics). The tracker file is the single
source of truth.

## Query tool
```
# per-session max context + final spend estimate (python3, no deps):
python3 eda-platform/tools/usage_summary.py
```
Output is printed to stdout and appended to
`project_state/TOKEN_OPTIMIZATION_LOG.md` when run with `--record`.

## Before/after protocol (used by BEFORE_AFTER_REPORT.md)
1. Run `usage_summary.py` → baseline row.
2. Do one representative task (e.g. a ctest run + a file edit) in a
   fresh `/clear`ed session.
3. Run `usage_summary.py --record` → after row.
4. Compare `input_tokens` per task; no percentage claims beyond the two
   rows that actually bracketed the change.
