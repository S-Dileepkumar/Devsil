# PROJECT_STATE — DevSil (updated 2026-12-21)

- **Build & Tests:** Full real build (Slang + LLVM + OpenSSL) `29/29` CTest suites PASS (`109.09s`).
- **External Compliance:** `chipsalliance/sv-tests` `635/644` (`98.6%` w/ `--with-uvm`, `68/72` = `94.4%` expected-fail rejected); `antmicro/verilator-verification` `77/147` (`52.4%`, incl. `10/10` asserts, `5/5` class, `13/13` class-params, `4/4` rand-types, `2/2` virtual-interfaces).
- **Completed Missions:** `T-001`–`T-035`, `T-P0`, `T-FST`, and `AI-016`–`AI-025` (**v0.1.0 Released · v0.2.0 Upgrades In Progress**).
- **Waveforms:** Dual-mode VCD and self-contained binary FST (`--format vcd|fst`).
- **Multi-Language & Diagnostics:** `DiagnosticSink` unified funnel (`--Werror-`, `--Wno-`, `--diag-format`), Verilog-1364 + DPI-C/C++ external-process bridge (`DPI_TESTS` 6/6).
- **Conformance & AI:** IEEE 1800-2017 §6.6 `EventRegion`, UVM extraction bridge (`src/uvm/`), SV linter with safe `.sv.bak` backup/undo (`src/lint/`), and `AiEngine` (`src/ai/`).
- **Repo & CI:** `.gitignore` cleaned to source + docs only; `.github/workflows/ci.yml` active; `scripts/git_sync.sh` used for git sync.
