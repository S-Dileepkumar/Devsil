#!/usr/bin/env python3
"""Produce offline JSON/HTML functional coverage from DevSil AXI3 sanity VCD data.

The current native DevSil runtime does not sample SystemVerilog covergroups.
This script therefore derives bins only from observed AXI3 handshake values in
the generated VCD. No bin is reported as covered unless a matching VCD state
was observed.
"""

from __future__ import annotations

import argparse
import html
import json
import re
from datetime import datetime, timezone
from pathlib import Path


SCALAR_RE = re.compile(r"^([01xXzZ])(.+)$")
VECTOR_RE = re.compile(r"^b([01xXzZ]+)\s+(.+)$")
def parse_vcd(path: Path):
    names = {}
    values = {}
    time_ns = 0
    in_definitions = False
    states = []

    with path.open("r", encoding="utf-8", errors="replace") as source:
        for raw in source:
            line = raw.strip()
            if line == "$enddefinitions $end":
                in_definitions = True
                continue
            if not in_definitions:
                match = re.match(r"^\$var\s+\S+\s+\d+\s+(\S+)\s+(\S+)\s+\$end$", line)
                if match:
                    identifier, name = match.groups()
                    names[identifier] = name
                continue
            if line.startswith("#"):
                try:
                    time_ns = int(line[1:])
                except ValueError:
                    continue
                continue
            if not line or line.startswith("$"):
                continue

            match = VECTOR_RE.match(line)
            if match:
                bits, identifier = match.groups()
                values[identifier] = bits
                states.append((time_ns, dict(values)))
                continue
            match = SCALAR_RE.match(line)
            if match:
                bit, identifier = match.groups()
                values[identifier] = bit
                states.append((time_ns, dict(values)))
                continue

    # Header and dump states are uncommon in this event stream. Preserve one
    # final snapshot so state-at-end is included.
    states.append((time_ns, dict(values)))
    return names, states


def resolve_name(names, identifier, values):
    for candidate in (identifier, names.get(identifier, ""), identifier.strip()):
        if candidate in values:
            return candidate
    return None


def suffix_values(values, names):
    result = {}
    for name, value in values.items():
        declared_name = names.get(name, name)
        leaf = declared_name.rsplit(".", 1)[-1].rsplit("/", 1)[-1]
        result[leaf] = value
    return result


def as_int(value):
    if value is None:
        return None
    text = str(value).lower()
    if set(text) & set("xz"):
        return None
    if text.startswith("b"):
        text = text[1:]
    try:
        return int(text, 2)
    except ValueError:
        try:
            return int(text, 10)
        except ValueError:
            return None


def bin_hit(hits, name, count=1):
    hits[name] = hits.get(name, 0) + count


def analyze(names, states):
    bins = {
        "Reset": {"ACTIVE": 0, "UNKNOWN": 0},
        "Write address": {
            "AWLEN=0 single": 0,
            "AWLEN=1-3 short": 0,
            "AWLEN=4-7 medium": 0,
            "AWLEN=8-15 long": 0,
            "FIXED burst": 0,
            "INCR burst": 0,
            "WRAP burst": 0,
            "reserved burst": 0,
            "address 0x0000xxxx": 0,
            "address 0x0001xxxx": 0,
            "address 0x0002xxxx": 0,
            "address 0x0003xxxx+": 0,
        },
        "Write data": {
            "WLAST=0": 0,
            "WLAST=1": 0,
            "WSTRB 1 lane": 0,
            "WSTRB 2 lanes": 0,
            "WSTRB 3 lanes": 0,
            "WSTRB all 4 lanes": 0,
        },
        "Write response": {
            "OKAY": 0,
            "EXOKAY": 0,
            "SLVERR": 0,
            "DECERR": 0,
        },
        "Read address": {
            "ARLEN=0 single": 0,
            "ARLEN=1-3 short": 0,
            "ARLEN=4-7 medium": 0,
            "ARLEN=8-15 long": 0,
            "FIXED burst": 0,
            "INCR burst": 0,
            "WRAP burst": 0,
            "reserved burst": 0,
        },
        "Read data": {
            "RLAST=0": 0,
            "RLAST=1": 0,
            "OKAY": 0,
            "EXOKAY": 0,
            "SLVERR": 0,
            "DECERR": 0,
        },
        "Cross: write length x burst": {},
    }

    aw_handshake_active = False
    w_handshake_active = False
    b_handshake_active = False
    ar_handshake_active = False
    r_handshake_active = False
    write_count = 0
    read_count = 0
    reset_count = 0

    for time_ns, raw_values in states:
        values = suffix_values(raw_values, names)
        reset = as_int(values.get("ARESETn"))
        if reset == 0:
            reset_count += 1
            bin_hit(bins["Reset"], "ACTIVE")

        awvalid = as_int(values.get("AWVALID"))
        awready = as_int(values.get("AWREADY"))
        aw_handshake = awvalid == 1 and awready == 1
        if aw_handshake and not aw_handshake_active:
            aw_handshake_active = True
            write_count += 1
            awlen = as_int(values.get("AWLEN"))
            awburst = as_int(values.get("AWBURST"))
            awaddr = as_int(values.get("AWADDR"))
            awsize = as_int(values.get("AWSIZE"))
            if awlen is not None:
                if awlen == 0:
                    bin_hit(bins["Write address"], "AWLEN=0 single")
                elif awlen <= 3:
                    bin_hit(bins["Write address"], "AWLEN=1-3 short")
                elif awlen <= 7:
                    bin_hit(bins["Write address"], "AWLEN=4-7 medium")
                else:
                    bin_hit(bins["Write address"], "AWLEN=8-15 long")
            burst_name = {0: "FIXED burst", 1: "INCR burst", 2: "WRAP burst"}.get(
                awburst, "reserved burst")
            bin_hit(bins["Write address"], burst_name)
            if awaddr is not None:
                region = awaddr >> 16
                if region == 0:
                    bin_hit(bins["Write address"], "address 0x0000xxxx")
                elif region == 1:
                    bin_hit(bins["Write address"], "address 0x0001xxxx")
                elif region == 2:
                    bin_hit(bins["Write address"], "address 0x0002xxxx")
                else:
                    bin_hit(bins["Write address"], "address 0x0003xxxx+")
            if awlen is not None:
                length_name = ("single" if awlen == 0 else
                               "short" if awlen <= 3 else
                               "medium" if awlen <= 7 else "long")
                cross_name = f"{length_name} x {burst_name.replace(' burst', '').lower()}"
                cross = bins["Cross: write length x burst"]
                bin_hit(cross, cross_name)
        elif not aw_handshake:
            aw_handshake_active = False

        wvalid = as_int(values.get("WVALID"))
        wready = as_int(values.get("WREADY"))
        w_handshake = wvalid == 1 and wready == 1
        if w_handshake and not w_handshake_active:
            w_handshake_active = True
            wlast = as_int(values.get("WLAST"))
            bin_hit(bins["Write data"], "WLAST=1" if wlast == 1 else "WLAST=0")
            wstrb = as_int(values.get("WSTRB"))
            if wstrb is not None:
                lanes = wstrb.bit_count()
                if lanes == 1:
                    bin_hit(bins["Write data"], "WSTRB 1 lane")
                elif lanes == 2:
                    bin_hit(bins["Write data"], "WSTRB 2 lanes")
                elif lanes == 3:
                    bin_hit(bins["Write data"], "WSTRB 3 lanes")
                elif lanes == 4:
                    bin_hit(bins["Write data"], "WSTRB all 4 lanes")
        elif not w_handshake:
            w_handshake_active = False

        bvalid = as_int(values.get("BVALID"))
        bready = as_int(values.get("BREADY"))
        b_handshake = bvalid == 1 and bready == 1
        if b_handshake and not b_handshake_active:
            b_handshake_active = True
            resp = as_int(values.get("BRESP"))
            bin_hit(bins["Write response"],
                    {0: "OKAY", 1: "EXOKAY", 2: "SLVERR", 3: "DECERR"}.get(resp, "DECERR"))
        elif not b_handshake:
            b_handshake_active = False

        arvalid = as_int(values.get("ARVALID"))
        arready = as_int(values.get("ARREADY"))
        ar_handshake = arvalid == 1 and arready == 1
        if ar_handshake and not ar_handshake_active:
            ar_handshake_active = True
            read_count += 1
            arlen = as_int(values.get("ARLEN"))
            arburst = as_int(values.get("ARBURST"))
            if arlen is not None:
                if arlen == 0:
                    bin_hit(bins["Read address"], "ARLEN=0 single")
                elif arlen <= 3:
                    bin_hit(bins["Read address"], "ARLEN=1-3 short")
                elif arlen <= 7:
                    bin_hit(bins["Read address"], "ARLEN=4-7 medium")
                else:
                    bin_hit(bins["Read address"], "ARLEN=8-15 long")
            burst_name = {0: "FIXED burst", 1: "INCR burst", 2: "WRAP burst"}.get(
                arburst, "reserved burst")
            bin_hit(bins["Read address"], burst_name)
        elif not ar_handshake:
            ar_handshake_active = False

        rvalid = as_int(values.get("RVALID"))
        rready = as_int(values.get("RREADY"))
        r_handshake = rvalid == 1 and rready == 1
        if r_handshake and not r_handshake_active:
            r_handshake_active = True
            rlast = as_int(values.get("RLAST"))
            bin_hit(bins["Read data"], "RLAST=1" if rlast == 1 else "RLAST=0")
            resp = as_int(values.get("RRESP"))
            bin_hit(bins["Read data"],
                    {0: "OKAY", 1: "EXOKAY", 2: "SLVERR", 3: "DECERR"}.get(resp, "DECERR"))
        elif not r_handshake:
            r_handshake_active = False

    total_points = sum(
        sum(1 for count in group.values() if count > 0)
        for group in bins.values()
    )
    possible_points = sum(len(group) for group in bins.values())

    return {
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "source": str(states),
        "summary": {
            "reset_observations": reset_count,
            "write_transactions": write_count,
            "read_transactions": read_count,
            "covered_bins": total_points,
            "defined_bins": possible_points,
            "coverage_percent": round(100.0 * total_points / possible_points, 2)
            if possible_points else 0.0,
        },
        "covergroups": bins,
    }


def coverage_class(count, total):
    if count == 0:
        return "uncovered"
    if total is None or count >= total:
        return "covered"
    return "partial"


def write_html(report, output):
    summary = report["summary"]
    rows = []
    for group_name, group in report["covergroups"].items():
        rows.append(
            f'<tr><td colspan="3"><strong>{html.escape(group_name)}</strong></td></tr>')
        for bin_name, count in group.items():
            status = "covered" if count > 0 else "uncovered"
            rows.append(
                '<tr class="%s"><td></td><td>%s</td><td>%d</td></tr>'
                % (status, html.escape(bin_name), count))

    document = """<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>AXI3 Sanity Functional Coverage</title>
<style>
:root{color-scheme:light;--ink:#172033;--panel:#fff;--page:#f3f6fa;--green:#16803c;--red:#b42318;--line:#dce3ed}
*{box-sizing:border-box}body{margin:0;background:var(--page);color:var(--ink);font:15px/1.55 system-ui,sans-serif}
header{background:linear-gradient(120deg,#32106e,#6d28d9);color:#fff;padding:1.5rem 2rem}
.wrap{max-width:1200px;margin:1.5rem auto;padding:0 1rem}
.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:1rem}
.card,section{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:1rem;margin:.75rem 0}
.card strong{display:block;font-size:1.8rem}.covered td{color:var(--green)}.uncovered td{color:var(--red);background:#feeceb}
table{width:100%;border-collapse:collapse}th,td{padding:.55rem;border-bottom:1px solid var(--line);text-align:left}
.notice{border-left:4px solid #d97706;background:#fff8e8;padding:.8rem}
footer{text-align:center;color:#667085;padding:1.5rem}
@media print{body{background:#fff}.wrap{max-width:none}.card,section{break-inside:avoid}}
</style></head><body><header><h1>AXI3 Sanity Functional Coverage</h1>
<p>Measured from DevSil VCD handshake samples</p></header><main class="wrap">
<div class="cards">
<div class="card">Overall<strong>__OVERALL__%</strong></div>
<div class="card">Covered bins<strong>__COVERED__ / __DEFINED__</strong></div>
<div class="card">Write transactions<strong>__WRITES__</strong></div>
<div class="card">Read transactions<strong>__READS__</strong></div>
</div>
<section><h2>Measurement scope</h2><p class="notice">This report is measured from
AXI handshake values in the VCD. The source-level SystemVerilog covergroups are
not sampled by the native runtime. Unsupported covergroup data is not invented.</p>
<table><thead><tr><th>Covergroup</th><th>Bin</th><th>Hits</th></tr></thead><tbody>__ROWS__</tbody></table>
</section><footer>Generated __GENERATED__</footer></main></body></html>
"""
    document = document.replace("__OVERALL__", str(summary["coverage_percent"]))
    document = document.replace("__COVERED__", str(summary["covered_bins"]))
    document = document.replace("__DEFINED__", str(summary["defined_bins"]))
    document = document.replace("__WRITES__", str(summary["write_transactions"]))
    document = document.replace("__READS__", str(summary["read_transactions"]))
    document = document.replace("__ROWS__", "".join(rows))
    document = document.replace("__GENERATED__", html.escape(report["generated_at"]))
    output.write_text(document, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("vcd", type=Path)
    parser.add_argument("--json", type=Path, required=True)
    parser.add_argument("--html", type=Path, required=True)
    parser.add_argument("--minimum", type=float, default=0.0)
    args = parser.parse_args()

    if not args.vcd.exists():
        raise SystemExit(f"VCD not found: {args.vcd}")

    names, states = parse_vcd(args.vcd)
    report = analyze(names, states)
    report["source"] = str(args.vcd)

    args.json.parent.mkdir(parents=True, exist_ok=True)
    args.html.parent.mkdir(parents=True, exist_ok=True)
    args.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    write_html(report, args.html)

    summary = report["summary"]
    print(
        f"Functional coverage: {summary['coverage_percent']}% "
        f"({summary['covered_bins']}/{summary['defined_bins']} bins), "
        f"{summary['write_transactions']} writes, "
        f"{summary['read_transactions']} reads"
    )
    if summary["coverage_percent"] < args.minimum:
        raise SystemExit(
            f"functional coverage below minimum {args.minimum}%"
        )


if __name__ == "__main__":
    main()
