# TOKEN OPTIMIZATION LOG — DevSil

## 2026-12-08 21:40 UTC — baseline (pre-change) — usage_summary.py

- rows=210 sessions=76
- top session input snapshots: 32,153,200 / 23,192,360 / 19,560,497 /
  19,288,663 / 17,364,226
- cache fields nonzero: 0 (gateway does not surface them)
- tracker's own estimated cost (sum of last row per session): $621.79

Changes applied same day (see DECISIONS.md):
1. `CLAUDE_CODE_AUTO_COMPACT_WINDOW` removed from global settings.json
2. session-management policy + project_state/ created
3. `filter_eda_log.py` added (EDA tool-output filtering)

## Next entry
Run `python3 eda-platform/tools/usage_summary.py --record` after ≥2
sessions under the new policy; compare rows above against the new row
and complete `eda-platform/docs/token-optimization/BEFORE_AFTER_REPORT.md`
with only measured numbers.
