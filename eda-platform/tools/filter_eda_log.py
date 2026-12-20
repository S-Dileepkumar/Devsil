#!/usr/bin/env python3
"""Filter EDA/build tool logs down to actionable lines for chat context.

Prints lines matching error/warning/failure/assert patterns with
up/down context; the full log stays on disk. Exit code: 1 if any failure
pattern matched, 0 otherwise (so it composes with shell pipelines).

Usage:
  filter_eda_log.py LOGFILE [-n CONTEXT] [-v PATTERN ...]
"""
import re
import sys

FAIL_RE = re.compile(
    r"(?i)\b(fail|error|warning|assertion failed|FAIL_|FAILED|FATAL|"
    r"\bERROR\b|\bFATAL\b|undefined reference|segmentation fault|abort\("
    r"|expected.*but got|expected.*but is)\b|^\s*(FAILED|ERROR|FAIL|WARN)"
)
LOC_RE = re.compile(r"([A-Za-z0-9_./\\-]+\.(cc|cpp|c|h|hpp|sv|v|py|cmake|txt|sh)):\d+")


def main() -> int:
    args = sys.argv[1:]
    ctx = 2
    extra = []
    infile = None
    i = 0
    while i < len(args):
        if args[i] == "-n" and i + 1 < len(args):
            ctx = int(args[i + 1])
            i += 2
        elif args[i] == "-v" and i + 1 < len(args):
            extra.append(args[i + 1])
            i += 2
        else:
            infile = args[i]
            i += 1
    src = open(infile) if infile else sys.stdin
    lines = src.read().splitlines() if infile else list(sys.stdin)

    keep = set()
    failed = False
    for n, line in enumerate(lines):
        if FAIL_RE.search(line) or any(re.search(p, line) for p in extra):
            failed = True
            keep.update(range(max(0, n - ctx), min(len(lines), n + ctx + 1)))
    out = []
    last = None
    for n in sorted(keep):
        if last is not None and n - last > 1:
            out.append("  ...")
        out.append(f"{n + 1:6d} | {lines[n]}")
        last = n
    m = LOC_RE.search("\n".join(lines[n] for n in keep) if keep else "")
    if m:
        out.append(f">> likely location: {m.group(0)}")
    print("\n".join(out) if out else "(no errors/warnings/failures matched)")
    if infile:
        print(f"// full log: {infile} ({len(lines)} lines)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
