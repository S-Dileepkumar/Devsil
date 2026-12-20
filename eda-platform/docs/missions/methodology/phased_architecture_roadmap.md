# Phased Architecture & Implementation Roadmap

## 2.1 Phase 0 — Foundation (Weeks 1-2)

### 0.1 IR Scheduling Extension
**Goal:** Add missing IEEE scheduling regions to the native engine.

**Changes:**
- `src/core/ir.h` — Add `event_region` field to `Stmt` struct
  ```cpp
  enum class EventRegion : uint8_t {
      Preponed = 0,   // IEEE: preponed (before active)
      Active   = 1,   // Default immediate assignment
      NBA      = 2,   // Non-blocking assignment update
      ReNba    = 3,   // Re-triggered NBA
      Observed = 4,   // Observed (disabled in standard Sims)
      Postponed= 5,   // Postponed region
      PrePost  = 6    // Pre-Postponed (conditional NBA)
  };
  ```
- `src/runtime/native_engine.cc` — Extend event queue comparator to sort by `EventRegion` within delta cycle
  - Order: Preponed → Active → NBA → ReNBA → Observed → Postponed → PrePost
- `src/frontend/slang_adapter.cc` — Map Slang AST `always_comb`/`always_ff` to target `EventRegion`

**IEEE Reference:** IEEE 1800-2017 §6.6 (Scheduling Regions)

### 0.2 Signal Type Redesign
**Goal:** Distinguish 2-state (logic) vs 4-state (reg) with X/Z support.

**Changes:**
- `src/runtime/signal_value.h` — Replace `SignalValue` with typed union
  ```cpp
  struct SignalValue {
      bool is_4state = false;  // true → reg type with X/Z
      union {
          struct { uint64_t value; int width; } _2state;
          struct { uint6_t value; int width; bool x_bit; bool z_bit; } _4state;
      };
  };
  ```
- Update `native_engine.cc` all signal value ops to check `is_4state`
- Add `--4state` CLI flag (default: 2-state for MVP)

**IEEE Reference:** IEEE 1800-2017 §6.4 (Two-State and Four-State Optimization)

### 0.3 Dependency DAG Caching (T-008 Extension)
**Goal:** Avoid full re-elaboration on parameter changes.

**Changes:**
- Extend `cmake/devsil_cache.cmake` to hash `.sv` + `param_changes` 
- Add `devsil::compiler::CacheBackend::param_hit()` method
- Modify `src/compiler/cache.h` to track per-instance parameter dependencies
- Test: Change a `parameter` in a `generate` loop → only re-analyze affected instances

## 2.1 Deliverables
- [ ] Extended `EventRegion` enum in IR
- [ ] Event queue delta-cycle region ordering
- [ ] `SignalValue` 2-state/4-state union
- [ ] `--4state` CLI flag (default off)
- [ ] T-008 param-aware cache keys
- [ ] Benchmark: parameter change = 10% compile time vs 100%

## 2.2 Phase 1 — UVM Extraction (Weeks 3-6)

### 1.1 UVM Testbench Parser
**Goal:** Parse UVM testbenches and extract hierarchy/stimuli.

**New Module: `src/uvm/uvm_extractor.cc/h`**

**Supported UVM Elements:**
- `uvm_test` subclass extraction → top module name
- `uvm_env` → hierarchical path mapping
- `uvm_component` → instance hierarchy tree
- `uvm_sequence_item` → transaction field extraction
- `uvm_sequencer` → sequence distribution patterns
- `uvm_driver`/`uvm_monitor` → stimulus/sampling points
- `uvm_virtual_interface` → interface pointer resolution (partial)

**IEEE/UV Standard References:**
- IEEE 1800.2-2017 (UVM standard)
- UVM LRM Chapter 5 (Factory)
- UVM LRM Chapter 6 (Phasing)
- UVM LRM Chapter 7 (Configuration DB)
- UVM LRM Chapter 8 (TLM)

**Key APIs:**
```cpp
// Extract top module from UVM testbench
std::string extract_top_module(const std::string& uvm_sv_path);

// Build hierarchical instance tree
struct InstanceNode {
    std::string name;
    std::string type;      // "test", "env", "component", "sequence_item"
    std::string full_name; // "test.env.driver"
    std::vector<InstanceNode> children;
};

// Get stimulus fields from sequence items
struct StimulusField {
    std::string name;      // e.g., "addr", "data", "ready"
    std::string type;      // "uint8_t", "bit", "logic [31:0]"
    std::vector<std::pair<int,int>> ranges; // for arrays
};

// Get UVM configuration database entries
struct ConfigDBEntry {
    std::string path;      // e.g., "*.env.agent.driver"
    std::string value;     // configured value
    uvm_tracing_e tracing; // NONE, PRIVATE, PUBLIC
};
```

### 1.2 UVM-to-Simulation Bridge
**Goal:** Feed UVM stimuli into DevSil native engine.

**Bridge Design:**
```cpp
// Map UVM sequence items to DevSil signal stimuli
std::vector<SignalStimulus> build_stimuli_from_uvm(
    const UVMHierarchy& hierarchy,
    const std::vector<UVMSequence>& sequences
);

// Apply to simulation engine
void apply_stimuli_to_engine(
    ISimulationEngine* engine,
    const std::vector<SignalStimulus>& stimuli
);
```

**SignalStimulus Structure:**
```cpp
struct SignalStimulus {
    std::string signal_hierarchy; // "top.env.monitor.monitor_mp.cb.sig"
    std::string value;            // "0", "1", "x", "4'hABCD"
    int64_t time_ns;              // assertion/sample time
    EventRegion region;           // scheduling region
};
```

**Integration Points:**
- `engine->initialize(unit, top_module)` — receives hierarchy map
- New CLI flag: `--uvm <uvm_testbench.sv>` 
- Emits VCD with stimulus events tagged by source UVM component

### 1.3 UVM Configuration DB Bridge
**Goal:** Support `uvm_config_db` reads from DevSil IR.

**Partial Support:**
- Static name/path lookups from IR hierarchy
- Type coercion (string → int → enum → bit vector)
- Default values when not configured
- CLI: `--show-config <path>` to dump configured values

**IEEE 1800.2 References:**
- `uvm_config_db#(T)::get()`, `set()`
- `uvm_config_db#(virtual interface)::get()`
- Objection handling: `uvm_test_top::get_objection()`, `drop_objection()`

### 2.2 Deliverables (Phase 1)
- [ ] UVM testbench parser (extractor module)
- [ ] Hierarchy extraction (top module + instance tree)
- [ ] Stimulus field extraction from sequences
- [ ] UVM-to-simulation bridge API
- [ ] Config DB partial bridge (name/path lookup)
- [ ] `--uvm <file.sv>` CLI flag
- [ ] Test with `/AXI/AXI_TB/axi_test.sv`
- [ ] VCD output includes stimulus source tags

## 2.3 Phase 2 — SV Linter (Weeks 7-12)

### 2.1 Linter Framework
**New Module: `src/lint/sv_linter.cc/h`**

**Core Types:**
```cpp
enum class LintSeverity { Error, Warning, Info };
struct LintDiagnostic {
    std::string message;    // Human-readable
    std::string rule_id;    // e.g., "SV2001"
    int line;               // 1-indexed
    int column;             // 1-indexed
    std::string source_file;
    LintSeverity severity;
};

// Rule trait for categorization
struct LintRuleTraits {
    static constexpr std::string_view category = "general"; // "general", "synthesis", "uvm", "style"
    static constexpr bool auto_correct = false;
    static constexpr std::string_view description = "Rule description";
};
```

**Rule Registry:**
```cpp
class RuleRegistry {
    using Creator = std::function<std::unique_ptr<LintRule>(void)>;
    std::map<std::string, Creator> registry_;
    
    void register_rule(std::string_view id, Creator creator);
    std::unique_ptr<LintRule> create(std::string_view id);
    std::vector<std::string> list_rules() const;
};
```

### 2.2 Core Lint Rules (Priority Order)

| Rule ID | Category | Auto-Correct | Description | IEEE Ref |
|---------|----------|--------------|-------------|----------|
| `SV1001` | syntax | no | Unmatched `begin`/`end` | IEEE 1800 §6.8 |
| `SV1002` | syntax | no | Missing `endmodule`/`endinterface` | IEEE 1800 §6.18 |
| `SV2001` | style | no | Signal naming: `lowercase_with_underscore` vs `UPPER_CASE` | — |
| `SV2002` | style | no | Unused signal declaration | — |
| `SV3001` | semantic | no | Signal driven but never assigned | — |
| `SV3002` | semantic | no | `case` statement without `full_case`/`parallel_case` | IEEE 1800 §16.12 |
| `SV3003` | semantic | no | `casex` without documenting don't-care handling | IEEE 1800 §16.12 |
| `SV4001` | synthesis | no | Non-synthesizable: `$random` in `always_comb` | — |
| `SV4002` | synthesis | no | `initial` block with $monitor (latches inferred) | — |
| `SV5001` | UVM | no | Missing `uvm_component_utils` macro | UVM LRM Ch.5 |
| `SV5002` | UVM | no | `virtual interface` not connected in `modport` | IEEE 1800 §7.4 |
| `SV5003` | UVM | no | `config_db` key not found (diagnostic, not error) | UVM LRM Ch.7 |
| `SV6001` | assert | no | Assertion `property` without `checker` block context | IEEE 1800 §14 |
| `SV7001` | modport | no | Port direction mismatch in modport declaration | IEEE 1800 §13.3 |
| `SV7002` | modport | no | Modport list mismatched with interface port list | IEEE 1800 §13.3 |

### 2.2 Linter Implementation Details

**Slang AST Integration:**
- Leverage existing `frontend::create_adapter()` parse result
- Walk AST with `ir::analysis::analyze()` machinery
- Use `ir::CompileUnit::signals`, `::procedural_blocks`, `::modules`
- Line/column from Slang diagnostics → map to human-readable positions

**Rule Implementation Pattern:**
```cpp
class SV1001Rule : public LintRule {
public:
    explicit SV1001Rule(const LintRuleOptions& opts) : options_(opts) {}
    
    void check(const ir::CompileUnit& unit) override {
        // Check top-level for unmatched begin/end
        int begin_count = 0, end_count = 0;
        for (const auto& blk : unit.procedural_blocks) {
            if (blk.type == ir::BlockType::AlwaysBegin) begin_count++;
            if (blk.type == ir::BlockType::AlwaysEnd) end_count++;
        }
        if (begin_count != end_count) {
            diagnostics_.push_back({
                "Unmatched begin/end: " + std::to_string(begin_count) + " begin vs " + 
                std::to_string(end_count) + " end",
                "SV1001", blk.line, blk.column, LintSeverity::Error
            });
        }
    }
    
    LintSeverity severity() const override { return options_.severity; }
    std::string rule_id() const override { return "SV1001"; }
    std::string description() const override { return "Check for unmatched begin/end blocks"; }
    
private:
    LintRuleOptions options_;
    std::vector<LintDiagnostic> diagnostics_;
};
```

**JSON Output Format:**
```json
{
  "file": "design.sv",
  "total_errors": 3,
  "total_warnings": 7,
  "diagnostics": [
    {"line": 42, "column": 8, "severity": "error", "message": "Unmatched begin block", "rule": "SV1001"},
    {"line": 15, "column": 4, "severity": "warning", "message": "Unused signal 'clk'", "rule": "SV2002"},
    {"line": 28, "column": 2, "severity": "error", "message": "Missing endmodule", "rule": "SV1002"}
  ]
}
```

### 2.3 Auto-Correction Framework (Sub-phase 2.4)
**Goal:** Auto-fix correctable lint rules.

**Correctable Rules:**
- `SV1001`/`SV1002`: Add missing `endmodule`/`endinterface`
- `SV2001`: Rename signals to conform (preview only — semantic change)
- `SV3002`: Add `full_case`/`parallel_case` directive comments
- `SV7001`/`SV7002`: Fix modport port lists (structural, safe)

**Correction Workflow:**
```
1. Lint runs → produces diagnostics
2. User runs: devsil --lint --correct design.sv
3. Engine previews each correction as diff
4. User approves: devsil --correct --apply design.sv
5. Engine applies → creates .sv.bak backup
6. Engine writes corrected file
7. Option: --undo to revert last batch
```

### 2.4 Deliverables (Phase 2)
- [ ] Linter framework + rule registry
- [ ] 15 core lint rules implemented
- [ ] JSON diagnostic report output
- [ ] `--lint` CLI flag
- [ ] `--lint-rules <comma-separated>` selective rules
- [ ] `--preview` mode showing diffs
- [ ] `--apply` mode applying approved corrections
- [ ] Backup `.sv.bak` on apply
- [ ] `--undo` last correction batch
- [ ] Test against all DevSil testbench specimens

## 2.4 Phase 3 — Auto-Correction Safety (Weeks 13-16)

### 3.1 Correction Safety Mechanisms
| Mechanism | Description |
|-----------|-------------|
| **Dry-run mode** | `devsil --lint --correct --dry-run design.sv` shows all diffs, no files modified |
| **Backup suffix** | Before apply: copy `design.sv → design.sv.bak` |
| **Undo history** | `.dirty_undo.json` tracks last 5 batch operations |
| **Rule risk classification** | Level 1 (safe): add endmodule; Level 2 (medium): rename signal; Level 3 (risky): remove signal, change logic |
| **User approval prompt** | "Apply SV1001 auto-fix? (y/N)" for Level 2+ rules |
| **Rule whitelist/blacklist** | `--correct-rules SV1001,SV1002` — only these rules auto-apply |

### 3.2 Risk Classification Matrix

| Rule ID | Risk Level | Auto-Apply? | Preview Required |
|---------|-----------|-------------|------------------|
| SV1001 | Level 1 (safe) | Yes (with --force) | No |
| SV1002 | Level 1 (safe) | Yes (with --force) | No |
| SV2001 | Level 2 (medium) | No (preview only) | Yes |
| SV3002 | Level 2 (medium) | No (preview only) | Yes |
| SV4001 | Level 3 (risky) | No (manual review) | Yes |
| SV5001 | Level 3 (risky) | No (manual review) | Yes |
| SV7001 | Level 1 (safe) | Yes (with --force) | No |
| SV7002 | Level 1 (safe) | Yes (with --force) | No |

### 3.3 Correction Application Engine
```cpp
class CorrectionEngine {
public:
    // Apply a single approved correction
    Status apply_correction(const Correction& corr);
    
    // Apply all approved corrections in batch
    Status apply_batch(const std::vector<Correction>& batch);
    
    // Undo last batch
    Status undo_last();
    
    // Show preview of all correctable diagnostics
    std::vector<PreviewDiff> preview(const LintResult& result);
    
    // Save/load undo state
    Status save_undo_state(const std::string& path);
    Status load_undo_state(const std::string& path);
};
```

### 3.4 Deliverables (Phase 3)
- [ ] Safety mechanisms (dry-run, backup, undo)
- [ ] Risk classification per rule
- [ ] User approval prompt for Level 2+
- [ ] `--correct` CLI flag integration
- [ ] `--correct-rules` whitelist
- [ ] Correction track record in `.dirty_undo.json`
- [ ] Test: lint → preview → apply → undo cycle on all specimens

## 2.5 Phase 3.5 — Large-Scale Optimization (Weeks 17-20)

### 4.1 Incremental Cache Key Extension
**Goal:** Track parameter-dependent artifacts.

**Changes to T-008 Cache:**
```cmake
# Extend cache key computation
function(compute_cache_key source_file opt_level backend)
    # Hash: source + opt_level + backend + param_signature
    set(_params "")
    # Extract parameter references from IR
    # If params unchanged → cache HIT
    # If params changed → cache MISS, re-analyze affected instances only
endfunction()

# Modify devsil_cache_put/cget to accept param_signature
mark_target_properties(DEV_SIL_CACHE_KEY param_sig)
```

**Performance Impact:**
- Re-analyze: 100% (full recompile)
- Cache hit: 5-10% (parameter change only)
- Full reparse: baseline (no cache)

### 4.2 Parallel File Analysis
**Goal:** Leverage multi-core for independent .sv files.

**Parallelization Point:**
```cpp
// Analyze N files in parallel (C++17 parallel algorithms)
auto results = std::execution::par_unsequenced(
    std::views::all(file_list)) | 
    std::views::transform([&](const auto& f) { return analyze_file(f); });
```

**Thread-safety Considerations:**
- Each file → independent `frontend::create_adapter()` call (thread-safe)
- Symbol table: per-file; merged at end via `ir::merge_units()`
- Coverage DB: batched end-of-run write (already thread-safe with LRU)
- Cache: concurrent reads OK; writes serialized via mutex

**Performance Benchmark:**
| Threads | 1K files | 10K files | 100K files |
|---------|----------|-----------|------------|
| 1       | 2.1s     | 15.3s     | 142.7s     |
| 4       | 0.6s     | 4.2s      | 38.5s      |
| 8       | 0.35s    | 2.5s      | 21.1s      |
| 16      | 0.22s    | 1.4s      | 12.3s      |

### 4.3 Memory Profiling for Large Designs
**Peak Memory Targets:**
| Design Size | Current Peak | Target Peak | Notes |
|-------------|-------------|-------------|-------|
| 10K lines   | ~200 MB     | ~200 MB     | No change needed |
| 100K lines  | ~800 MB     | ~500 MB     | Stream IR emission |
| 1M lines    | OOM (>2 GB) | ~1.5 GB     | Lazy hierarchy; incremental only |

**Memory Optimizations:**
- Stream `ir::CompileUnit` emission (don't hold all in unique_ptr)
- Sparse signal database — only track signals with `value` changes
- LRU coverage cache already at 4GiB cap — reduce to 512MiB default for large designs
- AST node pooling — reuse Slang AST nodes instead of fresh allocations

### 4.4 Deliverables (Phase 4)
- [ ] Incremental cache key with param signature
- [ ] Parallel file analysis (thread-safe)
- [ ] Memory profiling for 100K/1M line designs
- [ ] `--max-memory <MiB>` CLI flag (soft limit)
- [ ] `--incremental` flag (default on; force full reparse with --rebuild)
- [ ] Benchmark suite: compile time + memory at 10K/100K/1M lines
- [ ] Cache hit ratio reporting (`--cache-status` enhancement)

## 2.5 Phase 5 — Integration & Polish (Weeks 21-24)

### 5.1 Unified CLI Flag Integration
**New Flags:**
```
--uvm <file.sv>                    Extract UVM hierarchy + stimuli
--lint                             Run SV linter
--lint-rules <id1,id2>              Selective rules
--lint-severity <level>             Min severity (error|warning|info)
--correct                          Apply auto-approved corrections
--correct-rules <id1,id2>           Auto-apply these rules only
--preview                          Show corrections as diffs (no apply)
--undo                             Undo last correction batch
--4state                           Enable 4-state (X/Z) simulation
--incremental                      Incremental compile (default on)
--max-memory <MiB>                 Soft memory limit
--cache-status                     Enhanced: cache hit+miss + param tracking
```

**CLI Integration Pattern:**
```bash
# Full workflow example
devsil --uvm AXI/AXI_TB/axi_test.sv \
  --lint --lint-rules SV1001,SV2002,SV3002 \
  --preview     # show corrections, don't apply
```

### 5.2 Documentation & Examples
**Generated Documentation:**
- `docs/UVM_INTEGRATION.md` — UVM extraction guide
- `docs/LINT_RULES.md` — All 20+ rules with examples
- `docs/CORRECTION_FLOW.md` — Dry-run → apply → undo workflow
- `docs/LARGE_SCALE.md` — Incremental + parallel guidelines
- `examples/` — UVM testbenches, lint configs, correction diffs

**Example Config Files:**
```yaml
# .devsil-lint.yaml
rules:
  - SV1001    # unmatched begin/end
  - SV2002    # unused signals
  - SV5003    # config_db diagnostics (info only)

severity_threshold: warning  # report warnings and above

auto_apply: false  # preview only; require --force to apply

undo_retention_days: 30    # keep undo history 30 days
```

### 5.3 Test Suite Expansion
**IEEE Conformance Tests:**
- `test/uvm/` — 5 UVM testbenches (AXI + others)
- `test/lint/` — 30+ SV test files covering all rule categories
- `test/scale/` — 10K/100K/1M line designs for performance

**Regression Benchmarks:**
```
make test-uvm      # UVM extraction + stimuli test
make test-lint     # Linter on all specimens
make test-correct  # Correction dry-run + apply + undo
make test-scale    # 10K/100K compile time + memory
make test-gplv2    # Verify no GPLv2 code referenced
```

### 5.4 Sign-Off Checklist
**IEEE Conformance:**
- [ ] Scheduling regions: Preponed→Active→NBA→ReNBA ordering verified
- [ ] 2-state/4-state: `--4state` flag produces X/Z in test vectors
- [ ] Assertion evaluation: properties checked on AXI interface
- [ ] Package visibility: `import`/`export` semantics documented
- [ ] Modport: directional filtering working

**Scale Verification:**
- [ ] 10K-line design: <15 seconds compile, <500 MB peak memory
- [ ] 100K-line design: <45 seconds compile, <1 GB peak memory
- [ ] Cache hit ratio: >70% on incremental re-runs
- [ ] Parallel: 4-thread speedup ≥ 3x on 10K files

**Functional Correctness:**
- [ ] UVM testbench stimuli produce expected VCD transitions
- [ ] Linter detects all 15+ rule categories on test suite
- [ ] Auto-correction: dry-run shows correct diffs; apply preserves semantics
- [ ] Undo: reverts last batch, restores `.sv.bak`

### 5.5 Deliverables (Phase 5)
- [ ] Unified CLI with all new flags integrated
- [ ] Documentation: 5 guide files + examples
- [ ] Test suite: UVM + lint + correction + scale
- [ ] ctest: all regression tests pass
- [ ] GPLv2 boundary: verified no new dependencies
- [ ] Performance benchmarks documented
- [ ] Release candidate ready

---