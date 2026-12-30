# AXI3 VIP sanity example for DevSil.
# Run `make help` for targets and `make test` for a complete report run.

DEV_SIL ?= ../../build/src/DevSil
DURATION ?= 400
COVERAGE_DB ?= reports/axi3_code_coverage.db
COVERAGE_HTML ?= reports/axi3_code_coverage.html

TOP = axi3_sanity_tb.sv
UVM_INCLUDE = uvm
RTL_INCLUDE = rtl
VCD = axi3_sanity_tb.vcd

.PHONY: help test run clean reports

help:
	@printf '%s\n' \
		'AXI3 DevSil sanity targets:' \
		'  make run                       Run native simulation and code coverage' \
		'  make test                      Run simulation and check DevSil output artifacts' \
		'  make clean                     Remove generated reports and waveforms' \
		'' \
		'Variables:' \
		'  DEV_SIL=../../build/src/DevSil  DevSil executable' \
		'  DURATION=400                    Simulation duration in ns' \
		'  COVERAGE_DB=...                 SQLite code-coverage output' \
		'  COVERAGE_HTML=...               HTML code-coverage output'

reports:
	@mkdir -p reports

run: reports
	@test -x "$(DEV_SIL)" || { \
		printf 'DevSil executable not found: %s\n' "$(DEV_SIL)" >&2; \
		printf 'Build it with `make -C ../.. build` or set DEV_SIL.\n' >&2; \
		exit 127; \
	}
	"$(DEV_SIL)" "$(TOP)" -I "$(RTL_INCLUDE)" -I "$(UVM_INCLUDE)" \
		--top axi3_sanity_tb --uvm-fast --sim native --clock ACLK --duration "$(DURATION)" \
		--coverage-branch --coverage \
		--coverage-output "$(COVERAGE_DB)" \
		--coverage-html "$(COVERAGE_HTML)" \
		--format vcd

test: run
	@test -s "$(COVERAGE_DB)"
	@test -s "$(COVERAGE_HTML)"
	@test -s "$(VCD)"
	@printf 'AXI3 sanity artifacts:\n'
	@printf '  VCD: %s\n' "$(VCD)"
	@printf '  Code coverage SQLite: %s\n' "$(COVERAGE_DB)"
	@printf '  Code coverage HTML: %s\n' "$(COVERAGE_HTML)"

clean:
	@rm -f "$(COVERAGE_DB)" "$(COVERAGE_HTML)" "$(VCD)"
	@printf 'Removed AXI3 sanity reports and VCD.\n'
