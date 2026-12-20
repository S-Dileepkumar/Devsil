# UVM and SystemVerilog Integration Plan for DevSil

## Overview

This plan outlines the development of UVM (Universal Verification Methodology) integration and SystemVerilog linter/correction capabilities for the DevSil EDA workbench. The goal is to enable DevSil to parse, analyze, simulate, lint, and automatically correct very large Scale-SystemVerilog designs.

## Current State

**What Works:**
- Slang frontend parses SystemVerilog IR
- Native simulation engine with delta-cycle scheduler
- VCD waveform output
- SQLite coverage database (T-011)
- Verilator external process (GPL boundary respected)
- RTL intelligence report (module enumeration, structural analysis)

**What's Missing:**
- UVM testbench integration
- SystemVerilog linting
- Automatic correction rules
- Large-scale design handling

---

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────┐
│                    DEVSIL PIPELINE                          │
├─────────────────────┬──────────────────────┬────────────│
│       FRONTEND       │       IR LAYER       │  BACKEND   │
│  (Slang/stub)        │  (ir::CompileUnit)   │(llvm/text) │
│                      │                      │            │
│  ──▶ parse SV  ──────▶ AST  ──────▶ IR  ──────▶ Emit ────▶
│                      │                      │            │
├─────────────────────┼──────────────────────┼────────────│
│       ANALYSIS       │   TRANSFORMS       │  SIMULATION│
│  (structural,       │  (coverage,        │(native/ver-│
│   dependency,      │   dependency)      │ ilator)    │
│   dataflow)         │                      │            │
├─────────────────────┼──────────────────────┼────────────│
│       UVM LAYER      │   LINTING LAYER    │  UTILITIES │
│  (extract, check)   │  (rules, patterns) │(cache, db) │
│                      │                      │            │
└─────────────────────┴──────────────────────┴────────────┘
                                                │
                                 ┌────────────▼────────────┐
                                 │   LARGE-SCALE ENGINE     │
                                 │  (incremental, parallel) │
                                 └──────────────────────────┘
```

---

## Plan Sections

### 1. UVM Integration (Phase 1-2)

#### 1.1 UVM Testbench Extraction
**Goal:** Parse UVM testbenches and extract RTL hierarchy for simulation.

**Components:**
- `uvm_extractor.cc/h` — Parse UVM components, environments, tests
- `uvm_hierarchy.cc` — Build hierarchical name map (top.module.agent.driver, etc.)
- `uvm_runner.cc` — Interface with native/verilator engine

**Key UVM Elements to Support:**
- `uvm_test` — Test class hierarchy
- `uvm_env` — Environment container
- `uvm_component` — Base class for all UVM elements
- `uvm_sequence` / `uvm_sequence_item` — Transaction-level sequences
- `uvm_driver`, `uvm_monitor` — Stimulus/drivers
- `uvm_sequencer` — Sequence distribution

**Integration Points:**
- Extract top module name from UVM hierarchy
- Map UVM virtual interfaces to DevSil `axi_if`-like structures
- Provide stimulus patterns from sequences to simulation engine

**Example UVM Extraction:**
```sv
class axi_test extends uvm_test;
  axi_env env;
  function new(string name = "axi_test", uvm_component parent);
    super.new(name, parent);
  endfunction
  function void build_phase(uvm_phase phase);
    super.build_phase(phase);
    env = axi_env::type_id::create("env", this);
  endfunction
endclass

// Extracted: top_module="axi_test", hierarchy="axi_test.env.monitor"
```

#### 1.2 UVM-to-Simulation Bridge
**Goal:** Connect UVM test stimuli to DevSil simulation engine.

**Approach:**
1. Parse UVM sequences to get transaction patterns
2. Convert UVM `uvm_sequence_item` data to DevSim signal waveforms
3. Feed into native engine's signal database
4. Optionally drive via Verilator model for cycle-accurate verification

**Bridge API:**
```cpp
// Extract UVM test stimuli
std::vector<UVMTransaction> extract_uvm_stimuli(const std::string& uvm_testbench);

// Apply to simulation
engine->apply_stimuli(stimuli_vector);
```

---

### 2. SystemVerilog Linter (Phase 1-3)

#### 2.1 Linter Architecture
**Goal:** Parse SV files and report style/syntax/semantic issues.

**Components:**
- `sv_linter.cc/h` — Main linting entry point
- `sv_rule.cc/h` — Individual lint rule implementation
- `rule_registry.cc` — Register and discover rules

**Rule Categories:**

| Category | Rules | Example |
|----------|-------|---------|
| **Syntax** | Unmatched begin/end, missing `endmodule` | ` Missing endmodule at line 42` |
| **Style** | Naming conventions, line length | ` awvalid should be AWVALID` |
| **Semantic** | Unused signals, opaque case statements | ` Signal 'data' never driven` |
| **Synthesis** | Non-synthesizable constructs | ` always_comb with $display` |
| **UVM** | Missing `uvm_component_utils` | ` Missing uvm_component_utils macro` |

**Slang Integration:**
- Leverage existing Slang AST from frontend
- Walk AST nodes and check patterns
- Report line/column positions from Slang diagnostics

**Example Lint Rule — Unused Signal:**
```cpp
class UnusedSignalRule : public LintRule {
public:
    void check(const ir::CompileUnit& unit) override {
        for (const auto& [name, signal] : unit.signals) {
            if (signal.uses.empty()) {
                diagnostics.push_back({
                    .message = "Unused signal: " + name,
                    .line = signal.first_line,
                    .severity = LintSeverity::Warning
                });
            }
        }
    }
};
```

#### 2.2 Linter Output Format
**JSON Report:**
```json
{
  "file": "design.sv",
  "total_errors": 5,
  "total_warnings": 12,
  "diagnostics": [
    {
      "line": 42,
      "column": 8,
      "severity": "error",
      "message": "Unmatched begin block",
      "rule": "SV1001"
    },
    {
      "line": 15,
      "column": 4,
      "severity": "warning",
      "message": "Signal 'clk' driven but never read",
      "rule": "SV2002"
    }
  ]
}
```

---

### 3. Automatic Correction (Phase 2-4)

#### 3.1 Correction Framework
**Goal:** Auto-fix common SystemVerilog issues.

**Correction Types:**

| Type | Example | Auto-Fix |
|------|---------|----------|
| **Syntax** | Missing `endmodule` | Add `endmodule` at file end |
| **Style** | Lowercase signal names | Rename `my_clk` → `MY_CLK` |
| **Semantic** | Unused signal declaration | Remove signal declaration |
| **Synthesis** | `$random` in always_comb | Replace with `rand` keyword |
| **UVM** | Missing `uvm_component_utils` | Add macro at class top |

**Correction Engine:**
- `correction_engine.cc` — Apply fixes to SV source files
- `fixit_applier.cc` — Text edits with range tracking
- `rollback_db.json` — Track applied corrections for undo

**Example Correction — Fix Unused Signal:**
```diff
-- Before
module top(
    input logic clk,
    input logic [7:0] din,
    output logic [7:0] dout
);
  logic [7:0] unused_debug;  // <-- removed
  always_comb begin
    dout = din;
  end
endmodule

-- After
module top(
    input logic clk,
    input logic [7:0] din,
    output logic [7:0] dout
);
  always_comb begin
    dout = din;
  end
endmodule
```

#### 3.2 Correction Priority & Safety
- **Level 1 (Safe):** Syntax errors, missing keywords
- **Level 2 (Semi-safe):** Style renames, format changes
- **Level 3 (Risky):** Semantic changes, synthesis implications
- User approval required for Level 3

**Safety Mechanisms:**
- Preview mode: show diff before applying
- `--dry-run` flag: show corrections without modifying
- `--undo` flag: revert last batch of corrections
- Backup `.sv.bak` before applying

---

### 4. Very Large Scale Handling (Phase 3-4)

#### 4.1 Incremental Analysis
**Goal:** Avoid re-analyzing unchanged designs.

**Approach:**
- SHA-256 cache key per source file (T-008 already has framework)
- Dependency DAG: track which files include which
- Cache hit/miss reporting (`--cache-status` flag)
- incremental IR emission only for changed files

**Cache Key Computation:**
```
key = SHA256( filename + opt_level + backend + dep_dag_key )
```

**Incremental Pipeline:**
```
1. Compute cache keys for all .sv files
2. GET from CacheBackend if keys match
3. If miss: parse + analyze + emit only changed files
4. PUT new artifacts under computed keys
```

#### 4.2 Parallel Processing
**Goal:** Leverage multi-core for large designs.

**Parallelization Points:**
- File-level parallelism: analyze independent .sv files concurrently
- AST walking: parallel dataflow analysis
- Simulation: distributed delta-cycle scheduling (future)

**Threading Model:**
```cpp
// Analyze N files in parallel
auto results = parallel::map(
    file_list,
    [&](const std::string& f) { return analyze_file(f); },
    workers::hardware_concurrency()
);
```

#### 4.3 Memory & Performance
**Large Design Constraints:**
- Designs > 100K lines SV
> 500 simultaneous signals
> 100+ clock domains
> Complex hierarchical structure

**Mitigations:**
- LRU coverage cache (INF-005, already 4GiB cap)
- Streamed VCD output (don't buffer entire simulation)
- Sparse signal database (only track driven signals)
- Configurable analysis depth (--opt-level 0-3)

---

## Implementation Roadmap

### Phase 1: UVM Extraction (4 weeks)
- [ ] UVM testbench parser (uvm_extractor)
- [ ] Hierarchy extraction and name mapping
- [ ] Basic UVM-to-signal bridge
- [ ] Test with AXI4 UVM testbenches
- [ ] Integration with `--sim native`

### Phase 2: SV Linter (6 weeks)
- [ ] Linter framework and rule registry
- [ ] 20 core lint rules (syntax, style, semantic)
- [ ] Slang AST integration
- [ ] JSON diagnostic report output
- [ ] Test against DevSil testbench suite

### Phase 3: Auto-Correction (6 weeks)
- [ ] Correction engine framework
- [ ] 10 auto-fix rules with preview
- [ ] `--dry-run` and `--undo` flags
- [ ] Backup/restore system
- [ ] User approval flow for risky fixes

### Phase 4: Large-Scale Optimization (4 weeks)
- [ ] Incremental cache key computation
- [ ] Parallel file analysis
- [ ] Memory profiling for 100K+ line designs
- [ ] `--opt-level` integration (already exists as ENG-005)
- [ ] Performance benchmarking

### Phase 5: Integration & Polish (4 weeks)
- [ ] Unified CLI flags (`--lint`, `--correct`, `--uvm`)
- [ ] Documentation and examples
- [ ] Test suite expansion
- [ ] Performance regression testing
- [ ] GPLv2 boundary verification

---

## API Design

### Linter API
```cpp
// Lint a single file
LintResult lint_file(const std::string& sv_path);

// Lint multiple files
std::vector<LintResult> lint_directory(const std::string& dir);

// Run specific rule categories
LintResult lint_with_rules(
    const std::string& sv_path,
    const std::vector<std::string>& rule_ids
);

// Preview corrections
std::vector<Correction> preview_corrections(const LintResult& result);
```

### Correction API
```cpp
// Apply a single correction
bool apply_correction(const Correction& corr);

// Apply all previewed corrections
bool apply_all_previewed();

// Undo last correction batch
bool undo_last_batch();

// Get correction history
std::vector<CorrectionHistory> get_history();
```

### UVM Integration API
```cpp
// Extract UVM testbench information
UVMHierarchy extract_uvm_hierarchy(const std::string& uvm_sv_path);

// Get test stimuli from sequences
std::vector<SVStimulus> get_uvm_stimuli(const std::string& uvm_sv_path);

// Apply stimuli to simulation engine
void apply_uvm_stimuli(ISimulationEngine* engine, const std::vector<SVStimulus>& stimuli);
```

---

## Tool Integration Points

### Existing CLI Flags to Extend
```
--sim native|verilator                    (already exists)
--top <module>                           (already exists)
--duration <ns>                          (already exists)
--coverage                               (already exists)
--cache-status                           (already exists, Phase 1)
--opt-level <0-3>                        (already exists, ENG-005)
--rebuild                                (already exists, T-008)
```

### New CLI Flags to Add
```
--uvm                                    Enable UVM testbench extraction
--lint                                   Run SV linter
--correct                                Apply auto-fixes (with --dry-run option)
--lint-rules <rule_id>                   Specific rules to run
--lint-severity <level>                  Minimum severity to report
--preview                                Show corrections without applying
--undo                                   Undo last correction batch
```

### Existing File Structure Enhancements
```
src/uvm/                                  NEW: UVM extraction layer
src/lint/                                 NEW: SV linter layer
src/correction/                           NEW: Auto-correction layer
src/large_scale/                          NEW: Incremental/parallel pipeline
```

---

## Risk Assessment

| Risk | Mitigation |
|------|------------|
| **GPLv2 boundary violation** | Verilator remains external only; Slang+LLVM stay Apache 2.0 |
| **Performance regression** | Incremental cache; opt-level configurable; parallel only for independent files |
| **Incorrect lint rules** | Rule testing against known SV testcases; user preview before apply |
| **Complex UVM parsing** | Start with subset (uvm_test + uvm_env + sequences); expand incrementally |
| **User confidence in auto-fix** | `--dry-run` mode; backup `.bak` files; undo history; start with safe rules only |
| **Large design memory usage** | Streamed VCD; LRU coverage cache; configurable signal tracking |

---

## Success Metrics

**Phase 1 (UVM):**
- Parse 5/5 UVM testbenches from AXI repository
- Extract top module and hierarchical signal names
- Feed stimuli to native engine for simulation

**Phase 2 (Linter):**
- 20 lint rules implemented
- >90% rule accuracy on DevSil testbench suite
- JSON report generation working

**Phase 3 (Correction):**
- 10 auto-fix rules with >80% success rate
- `--dry-run` mode shows correct diffs
- `--undo` reverses corrections safely

**Phase 4 (Scale):**
- 100K-line design analyzed within 30 seconds
- Cache hit ratio >70% on re-runs
- Parallel analysis scales with core count

**Phase 5 (Polish):**
- Unified CLI with all new flags
- Documentation complete
- No GPLv2 boundary violations
- ctest regression pass

---

## Dependencies & Required Changes

### New Source Files
```
src/uvm/uvm_extractor.cc
src/uvm/uvm_extractor.h
src/lint/sv_linter.cc
src/lint/sv_linter.h
src/lint/rule_registry.cc
src/lint/rule_registry.h
src/correction/correction_engine.cc
src/correction/correction_engine.h
src/large_scale/incremental_analyzer.cc
src/large_scale/incremental_analyzer.h
```

### Modified Files
```
src/runtime/engine.h — Add UVM stimulus methods
src/runtime/native_engine.cc — Accept UVM stimuli
CMakeLists.txt — Add new subdirectories
src/Makefile — Build new targets
```

### Build System Updates
```cmake
# Add UVM layer
add_subdirectory(src/uvm)

# Add linter layer  
add_subdirectory(src/lint)

# Add correction layer
add_subdirectory(src/correction)

# Add large-scale layer
add_subdirectory(src/large_scale)
```

---

## Timeline Estimate

| Phase | Duration | Team |
|-------|----------|------|
| Phase 1: UVM Extraction | 4 weeks | 1 senior engineer |
| Phase 2: SV Linter | 6 weeks | 1 senior + 1 junior engineer |
| Phase 3: Auto-Correction | 6 weeks | 1 senior engineer |
| Phase 4: Large-Scale Opt. | 4 weeks | 1 senior engineer |
| Phase 5: Integration & Polish | 4 weeks | 1 senior + 1 QA engineer |

**Total: ~24 weeks (6 months) with 2 engineers**

**Milestone payments:**
- M1 (Week 4): UVM extraction working with 1 testbench
- M2 (Week 10): Linter with 15 rules, JSON reports
- M3 (Week 16): Correction with 8 auto-fix rules + preview
- M4 (Week 20): Large-scale performance benchmarks
- M5 (Week 24): Production-ready release

---

## Conclusion

This plan provides a structured pathway for extending DevSil from a basic RTL simulator to a comprehensive EDA tool with UVM verification, SystemVerilog linting, and automatic correction capabilities. The incremental approach—starting with UVM extraction, then linter, then correction, then scale optimization—allows for shippable deliverables at each stage while maintaining the GPLv2 boundary and performance constraints of the existing codebase.

The key architectural decisions (Slang-based parsing, incremental caching, user-approved corrections) ensure that the additions integrate cleanly with the existing Apache 2.0 codebase without introducing GPL dependencies or performance regressions.