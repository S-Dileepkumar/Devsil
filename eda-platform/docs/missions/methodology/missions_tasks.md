# Missions & Tasks — DevSil UVM/SV Integration

## Mission Overview
Structure the UVM/SystemVerilog integration work into concrete missions following the project's mission template pattern. Each mission has a Founder gate, deliverables, and maps to the phased roadmap.

---

## Mission T-008: Smart Rebuilds + Parameter Incrementality
**Founder:** T-008 Phase 3 gate in CMakeLists.txt — cache key baked at configure time, POST_BUILD PUT, per-target cache keys.

**Goal:** Extend T-008 smart rebuilds to be SystemVerilog-parameter-aware, so editing a `parameter` declaration only re-analyzes affected instances rather than forcing full recompilation.

### Tasks
| Task | Description | IEEE Ref | Deliverable |
|------|-------------|----------|-------------|
| T-008.1 | Extend `devsil_cache_put/cget` to accept `param_signature` hash (SHA-256 of parameter declarations referenced in IR) | — | Cache key includes param signature |
| T-008.2 | Modify `frontend::create_adapter()` output to track which `parameter` declarations each instance depends on (via `ir::CompileUnit::instance_params` map) | — | Param dependency DAG built at parse time |
| T-008.3 | Add `--incremental` CLI flag (default on); `--rebuild` forces full reparse regardless of cache | — | CLI control over incremental vs full |
| T-008.4 | When `param_signature` matches cache entry → skip parse/analyze for unchanged instances; only re-emit IR for affected instances | — | Compile time reduction: 10% of full for single-parameter change |
| T-008.5 | Benchmark: single-parameter change in 500-instance generate loop → 10% compile time vs 100% | — | Benchmark results in `methodology/` |

**Success Criterion:** `make incremental` after changing one `parameter` in a `generate` loop compiles in ≤10% of the original full-build time.

---

## Mission T-009: Scheduling Regions IEEE Conformance
**Founder:** IEEE 1800-2017 §6.6 (Scheduling Regions) — Preponed, Active, NBA, Re-NBA, Observed, Postponed, Pre-Postponed.

**Goal:** Implement full IEEE scheduling region ordering in the native delta-cycle engine; ensure simulation exhibits correct NBA ordering and race conditions.

### Tasks
| Task | Description | IEEE Ref | Deliverable |
|------|-------------|----------|-------------|
| T-009.1 | Add `EventRegion` enum to `src/core/ir.h` `Stmt` struct: Preponed, Active, NBA, ReNBA, Observed, Postponed, PrePost | IEEE 1800-2017 §6.6 | Enum added to IR |
| T-009.2 | Extend `Event` comparator in `src/runtime/native_engine.cc` to sort by `EventRegion` within delta cycle: Preponed → Active → NBA → ReNBA → Observed → Postponed → PrePost | IEEE 1800-2017 §6.6 | Delta-cycle region ordering implemented |
| T-009.3 | Map Slang `always_comb` → `EventRegion::Active`, `always_ff` → `EventRegion::NBA` in `src/frontend/slang_adapter.cc` | IEEE 1800-2017 §6.6 | Frontend assigns correct regions |
| T-009.4 | Add `--schedule-debug` CLI flag that prints per-event region assignment during simulation (for verification) | — | Debug tool for scheduling verification |
| T-009.5 | Benchmark: `race_test.sv` with `a <= b; b <= a;` in `always_ff` — after one delta cycle, both hold pre-cycle values; after two cycles, swapped (correct NBA) | IEEE 1800-2017 §6.6 | Race condition test passes |
| T-009.6 | Add `always_preponed` and `always_postponed` test specimens to `tests/specimens/` | IEEE 1800-2017 §6.6 | New test specimens for pre/postponed regions |

**Success Criterion:** `make test-schedule` passes all scheduling-region test specimens; NBA ordering correct in race conditions.

---

## Mission T-010: 2-State/4-State Typing
**Founder:** IEEE 1800-2017 §6.4 (Two-State and Four-State Optimization); project constraint: "RAII mandatory, no raw new/delete".

**Goal:** Distinguish 2-state (logic) vs 4-state (reg with X/Z) signal types; add `--4state` CLI flag; ensure X/Z propagation is correct and documented.

### Tasks
| Task | Description | IEEE Ref | Deliverable |
|------|-------------|----------|-------------|
| T-010.1 | Redesign `SignalValue` in `src/runtime/signal_value.h` with `is_4state` flag + union for 2-state/4-state storage | IEEE 1800-2017 §6.4 | SignalValue type-safe redesign |
| T-010.2 | Update all signal value operations in `src/runtime/native_engine.cc` to check `is_4state` and handle X/Z bits | IEEE 1800-2017 §6.4 | 4-state operations integrated |
| T-010.3 | Add `--4state` CLI flag (default: off/2-state); when enabled, X/Z propagate through assignments and logic ops | IEEE 1800-2017 §6.4 | CLI flag implemented |
| T-010.4 | Add `xz_test.sv` specimen with `assign c = a & b;` where a=1'bX, b=1'b0 → c=1'bX; without `--4state`, c=1'b1 (documented behavior) | IEEE 1800-2017 §6.4 | New test specimen + behavioral test |
| T-010.5 | Emit diagnostic on `--4state` enable: "4-state mode: X/Z propagation supported; area/time overhead ~20%" | — | User awareness diagnostic |
| T-010.6 | Benchmark: 4-state overhead vs 2-state on 1K-signal design: ~20% slower, ~30% more memory | — | Benchmark results documented |

**Success Criterion:** `make test-4state` passes; X/Z behavior correct with/without `--4state`; overhead documented.

---

## Mission T-011: UVM Testbench Extraction Bridge
**Founder:** IEEE 1800.2-2017 (UVM standard); AXI4 environment at `/AXI/AXI_TB/axi_test.sv`.

**Goal:** Parse UVM testbenches, extract hierarchy + stimuli, feed into DevSil native simulation engine.

### Tasks
| Task | Description | IEEE Ref | Deliverable |
|------|-------------|----------|-------------|
| T-011.1 | Create `src/uvm/uvm_extractor.cc/h` — parse `uvm_test` subclass, `uvm_env`, `uvm_component` hierarchy; build instance tree with `full_name` paths | IEEE 1800.2-2017 §5-6 | UVM extractor module |
| T-011.2 | Extract `uvm_sequence_item` fields (rand fields, constraints) → `SignalStimulus` vectors with hierarchy paths | IEEE 1800.2-2017 §8-9 | Stimulus extraction |
| T-011.3 | Implement `build_stimuli_from_uvm()` bridge function — map UVM sequences to `std::vector<SignalStimulus>` | IEEE 1800.2-2017 | Bridge API |
| T-011.4 | Add `--uvm <file.sv>` CLI flag; when specified, extract UVM hierarchy + apply stimuli to native engine; emit VCD with source-component tags | IEEE 1800.2-2017 | CLI flag + integration |
| T-011.5 | Test with `/AXI/AXI_TB/axi_test.sv` — extract top="axi_test"; hierarchy depth ≥ 3 (test→env→agent→monitor); stimuli from at least 1 sequence applied; VCD shows stimulus events tagged | IEEE 1800.2-2017 | UVM testbench integration test |
| T-011.6 | Add `--show-config <path>` CLI flag to dump UVM config_db-like entries from IR hierarchy | IEEE 1800.2-2017 §7 | Config DB bridge partial support |

**Success Criterion:** `make test-uvm` passes (5/5 UVM testbenches parse + hierarchy extracted + stimuli applied → VCD has expected transitions).

---

## Mission T-012: SV Linter Framework
**Founder:** Need for IEEE conformance diagnostics before sign-off; 15+ rule categories.

### Tasks
| Task | Description | IEEE Ref | Deliverable |
|------|-------------|----------|-------------|
| T-012.1 | Create `src/lint/sv_linter.cc/h` — lint framework with `RuleRegistry`, `LintDiagnostic` struct, JSON report output | — | Linter framework |
| T-012.2 | Implement 15 core lint rules (SV1001-SV7002 as defined in roadmap) with Slang AST integration | IEEE 1800-2017 | 15 rules implemented |
| T-012.3 | Add `--lint` CLI flag; `--lint-rules <comma-separated>` selective rules; `--lint-severity <level>` filter | — | CLI integration |
| T-012.4 | Add `--preview` mode showing diffs for correctable rules; `--apply` mode with `.sv.bak` backup | — | Correction preview + apply |
| T-012.5 | Risk classification per rule (Level 1 safe / Level 2 medium / Level 3 risky) with user approval prompt for Level 2+ | — | Safety mechanism |
| T-012.6 | Test against all 8 DevSil testbench specimens + 7 dedicated lint test files | — | Linter test suite passes |

**Success Criterion:** `make test-lint` passes (15/15 rule categories covered on test suite; zero false positives).

---

## Mission T-013: Auto-Correction Safety Framework
**Founder:** User confidence in auto-fixes; risk of semantic corruption.

### Tasks
| Task | Description | Deliverable |
|------|-------------|-------------|
| T-013.1 | Implement dry-run mode: `devsil --lint --correct --dry-run design.sv` shows all diffs, no files modified | Dry-run works |
| T-013.2 | Before any apply: copy `design.sv → design.sv.bak` | Backup created |
| T-013.3 | Implement `--undo` to revert last correction batch from `.dirty_undo.json` history | Undo works |
| T-013.4 | Rule risk classification: Level 1 (safe: add endmodule), Level 2 (medium: rename signal, preview required), Level 3 (risky: manual review only) | Classification matrix |
| T-013.5 | User approval prompt for Level 2 rules: "Apply SV2001 auto-fix? [y/N]" | Prompt implemented |
| T-013.5 | Limit undo history to last 5 batches; save/load from `~/.devsil/undo_history.json` | History persistence |

**Success Criterion:** `make test-correct` passes (dry-run → apply → undo cycle on all specimens).

---

## Mission T-014: Large-Scale Optimization
**Founder:** Designs >100K lines; incremental compile; parallel processing.

### Tasks
| Task | Description | Deliverable |
|------|-------------|-------------|
| T-014.1 | Extend cache key computation to include param signature (T-008.1) | Param-aware cache |
| T-014.2 | Parallel file analysis with `std::execution::par_unsequenced` — thread-safe file-level parallelism | Parallel analysis |
| T-014.2 | `--max-memory <MiB>` soft limit with LRU eviction pressure; automatic coverage DB eviction (INF-005) | Memory limit |
| T-014.2 | `--incremental` flag (default on); `--rebuild` forces full reparse | CLI control |
| T-014.3 | Benchmark 10K/100K/1M line designs: compile time + peak RSS | Benchmark results |
| T-014.4 | Cache hit ratio reporting via enhanced `--cache-status` (include param hit/miss) | Reporting |

**Success Criterion:** `make test-scale` passes (10K <15s/500MB; 100K <45s/1GB; cache hit >60%).

---

## Mission T-015: GPLv2 Boundary Verification
**Founder:** Strict "Never link GPLv2 Verilator into DevSil binaries" — external process boundary only.

### Tasks
| Task | Description | Verification |
|------|-------------|------------|
| T-015.1 | `ldd ./bin/DevSil` shows no libverilator; Verilator invoked only via `DEV_SIL_VERILATOR_ROOT/bin/verilator` | No libverilator linked |
| T-015.2 | Frontend links against `slang::slang` (Apache 2.0); LLVM modules are Apache 2.0 | Apache 2.0 only |
| T-015.3 | Add `make test-gplv2` target; verify passes on every commit | CI gate |
| T-015.4 | Document GPL boundary in CLAUDE.md (already present) | Documented |

**Success Criterion:** `make test-gplv2` passes; no GPLv2 code linked into binary.

---

## Mission Integration Map

| Mission | Depends On | Duration | Founder Gate |
|---------|-----------|----------|--------------|
| T-008 (Smart Rebuilds) | None | Weeks 1-2 | CMakeLists.txt T-008 gate |
| T-009 (Scheduling) | T-008.1 | Weeks 3-6 | IEEE 1800-2017 §6.6 |
| T-010 (2/4-State) | T-009.1 | Weeks 3-6 | IEEE 1800-2017 §6.4 |
| T-011 (UVM Extraction) | T-009.1, T-010.1 | Weeks 7-10 | IEEE 1800.2-2017 |
| T-012 (Linter) | T-010.1 | Weeks 11-14 | IEEE 1800-2017 |
| T-013 (Auto-Correction) | T-012.1-2 | Weeks 15-16 | Safety-first |
| T-014 (Large-Scale) | T-008.1, T-012.1 | Weeks 17-20 | Scale feasibility |
| T-015 (GPLv2) | All | Weeks 1-22 (continuous) | Apache 2.0 mandate |

## Execution Strategy

**Parallel Workstreams (Weeks 1-10):**
- **Workstream A (T-008 + T-009 + T-010):** Foundation — scheduling regions, 2/4-state typing. These are interdependent (IR changes affect both scheduling and typing). Can be done by 1 senior engineer.

- **Workstream B (T-011):** UVM extraction. Depends on IR being stable (T-009 complete). Can start once IR schema is frozen.

- **Workstream C (T-012 + T-013):** Linter + correction. Starts once frontend IR is stable. Can parallel with Workstream B.

**Sequential Handoff:**
1. Weeks 1-2: T-008 foundation (cache key extension)
2. Weeks 3-6: T-009 + T-010 (scheduling + typing) — these enable T-011
3. Weeks 7-10: T-011 (UVM extraction) — enables T-012
4. Weeks 11-14: T-012 + T-013 (linter + correction)
5. Weeks 15-20: T-014 (large-scale optimization)
6. Weeks 21-24: T-015 (GPLv2 verification + sign-off) + integration

**Milestone Deliverables:**
- M1 (Week 4): T-008 + T-009 partial — scheduling regions working; race test passes
- M2 (Week 8): T-010 complete — 2/4-state working; --4state flag
- M3 (Week 10): T-011 complete — UVM extraction with AXI testbench
- M4 (Week 14): T-012 + T-013 complete — linter + correction with safety
- M5 (Week 20): T-014 complete — large-scale benchmarks
- M6 (Week 24): All missions complete — release candidate

---