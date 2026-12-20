#!/usr/bin/env python3
"""Manual check: DevSil CLI against all specimens."""
import subprocess, sys, os, re

REPO = "/home/dileep_kumar/devils_cage"
BIN = os.path.join(REPO, "build", "src", "DevSil")

EXPECTED = {
    "adder.sv": (5, 1),
    "alu.sv": (4, 1),
    "dual_port_ram.sv": (7, 1),
    "ff_counter.sv": (3, 1),
    "ring_osc_guard.sv": (3, 0),
    "srlatch.sv": (4, 1),
}

fail = 0
for sv in sorted(os.listdir(os.path.join(REPO, "tests", "specimens"))):
    if not sv.endswith(".sv"):
        continue
    bn = sv
    full = os.path.join(REPO, "tests", "specimens", sv)
    try:
        result = subprocess.run([BIN, full], capture_output=True, text=True, timeout=30)
        output = result.stdout + result.stderr
        rc = result.returncode
    except Exception as e:
        output = str(e)
        rc = 1

    # Parse output
    top = "(none)"
    modules = "?"
    ports = "?"
    diag = ""

    for line in output.splitlines():
        stripped = line.strip()
        if stripped.startswith("Top module:"):
            top = stripped.split(":", 1)[1].strip()
        elif "Modules found:" in stripped:
            parts = stripped.split("Modules found:")[1].strip()
            modules = parts.split()[0] if parts else "?"
        elif stripped.startswith("Ports:"):
            ports = stripped.split(":", 1)[1].strip()
        elif stripped.startswith("Diagnostics:"):
            diag = stripped.split(":", 1)[1].strip()

    # Also parse JSON METRICS if present
    m = re.search(r'"modules"\s*:\s*(\d+)', output)
    if m:
        modules = m.group(1)

    exp_ports, exp_modules = EXPECTED.get(bn, (None, None))

    # Determine status
    # Diagnostics count "0" is clean; only non-zero counts are errors.
    has_errors = rc != 0 or (diag and diag != "0")
    if has_errors:
        status = "FAIL (exit code or errors visible)"
        actual_mods = "?"
    elif exp_modules == 0:
        # Compile-error specimen: only the module count is checkable
        # (no Ports line exists when the unit is empty).
        if int(modules) == 0:
            status = "PASS"
        else:
            status = f"FAIL (got modules={modules}, expected 0)"
            fail = 1
    elif modules == "?" and exp_modules is not None:
        status = "FAIL (no metrics)"
        actual_mods = "?"
    elif int(modules) == exp_modules and ports == str(exp_ports):
        status = "PASS"
    else:
        status = f"FAIL (got modules={modules} ports={ports}, expected modules={exp_modules} ports={exp_ports})"
        fail = 1

    print(f"{bn}: {status}")
    print(f"  Top: {top}  Ports: {ports}  Modules: {modules}")
    if diag:
        print(f"  Diagnostics: {diag}")
    print()

print(f"=== Overall: {'PASS' if fail == 0 else 'FAIL'} ===")
sys.exit(fail)