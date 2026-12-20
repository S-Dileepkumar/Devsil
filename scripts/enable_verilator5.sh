#!/bin/bash
# T-005 — enable Verilator 5.050 for this shell.
# VerilatorDriver already prefers /tools/verilator/5.050/bin/verilator;
# source this for PATH-based tools / interactive use:  source scripts/enable_verilator5.sh

# Remove any existing Verilator paths
PATH=$(echo "$PATH" | tr ':' '\n' | grep -v '/tools/verilator/' | paste -sd ':' -)

export VERILATOR_VERSION=5.050
unset VERILATOR_ROOT

export PATH=/tools/verilator/5.050/bin:$PATH

hash -r

echo "=== Verilator 5.050 enabled ==="
which verilator
verilator --version
verilator -V | grep VERILATOR_ROOT
