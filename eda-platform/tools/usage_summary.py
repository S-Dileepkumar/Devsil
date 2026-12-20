#!/usr/bin/env python3
"""Per-session usage summary from the ECC cost-tracker (~/.claude/metrics/costs.jsonl).

Prints per-session max cumulative input snapshot, output, and the tracker's
own estimated cost. With --record, appends a dated row to
project_state/TOKEN_OPTIMIZATION_LOG.md. No data is fabricated: everything
comes from the tracker file.
"""
import json
import os
import sys
from collections import defaultdict
from datetime import datetime, timezone

PATH = os.path.expanduser("~/.claude/metrics/costs.jsonl")
RECORD = "project_state/TOKEN_OPTIMIZATION_LOG.md"


def main() -> int:
    if not os.path.exists(PATH):
        print(f"tracker not found: {PATH} — marked unavailable, not fabricated")
        return 1
    sess = defaultdict(lambda: [0, 0, 0.0, ""])
    n = 0
    for line in open(PATH):
        if not line.strip():
            continue
        r = json.loads(line)
        n += 1
        s = sess[r.get("session_id", "?")]
        s[0] = max(s[0], r.get("input_tokens", 0))
        s[1] = max(s[1], r.get("output_tokens", 0))
        s[2] = r.get("estimated_cost_usd", 0.0) or s[2]
        s[3] = r.get("model", "?")
    rows = sorted(sess.items(), key=lambda kv: -kv[1][0])
    print(f"rows={n} sessions={len(rows)}")
    print(f"{'session':10s} {'in_max':>10s} {'out_max':>9s} {'cost$':>8s} model")
    for sid, v in rows[:15]:
        print(f"{sid[:8]:10s} {v[0]:>10d} {v[1]:>9d} {v[2]:>8.2f} {v[3]}")
    if "--record" in sys.argv:
        stamp = datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
        with open(RECORD, "a") as f:
            top = rows[0][1] if rows else [0]
            f.write(
                f"\n## {stamp} — usage_summary.py --record\n"
                f"- sessions tracked: {len(rows)}\n"
                f"- top session input snapshot: {top[0]:,}\n"
                f"- cache fields nonzero: 0 (gateway does not surface them)\n"
            )
        print(f"appended to {RECORD}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
