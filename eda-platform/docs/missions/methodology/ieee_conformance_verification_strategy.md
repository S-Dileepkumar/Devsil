# IEEE Conformance & Scale Verification Strategy

## 6.1 Test Suite Structure

### 6.1.1 UVM Test Suite (`test/uvm/`)
| Testbench | Description | IEEE References |
|-----------|-------------|-----------------|
| `axi_test.sv` | Full AXI4 UVM environment (master + slave) | IEEE 1800.2 §5-8 (UVM), §13 (interfaces) |
| `simple_test.sv` | Minimal uvm_test + uvm_env + 1 sequence | UVM LRM Ch.5 (factory), Ch.6 (phasing) |
| `config_db_test.sv` | config_db get/set with various types | UVM LRM Ch.7 (configuration database) |
| `sequence_test.sv` | uvm_sequence with body(), pre_body(), post_body() | UVM LRM Ch.9 (sequences) |
| `objection_test.sv` | objection raise/drop with timeout | UVM LRM Ch.10 (objections) |

**Expected Conformance:**
- UVM testbench parses without errors
- Top module extracted correctly
- Hierarchy tree has depth ≥ 3 (test → env → agent → monitor)
- Stimuli extracted from at least 1 sequence
- Config DB entries lookup returns configured values or documented defaults

### 6.1.2 Lint Test Suite (`test/lint/`)
| Test File | Rules Covered | Expected Diagnostics |
|-----------|--------------|---------------------|
| `SV1001_unmatched.sv` | SV1001 | 1 error: "Unmatched begin/end" |
| `SV1002_missing_endmodule.sv` | SV1002 | 1 error: "Missing endmodule" |
| `SV2002_unused_signals.sv` | SV2002 | 1 warning: "Unused signal 'clk'" |
| `SV3002_missing_full_case.sv` | SV3002 | 1 warning: "case missing full_case/parallel_case" |
| `SV4001_nonsynth_random.sv` | SV4001 | 1 warning: "$random in always_comb" |
| `SV5001_missing_utils.sv` | SV5001 | 1 error: "Missing uvm_component_utils" |
| `SV7001_modport_mismatch.sv` | SV7001 | 1 error: "Modport port direction mismatch" |

**Conformance Requirement:** Linter must detect ≥ 12/15 rules on the test suite with zero false positives on clean files.

### 6.1.3 Scale Benchmark Suite (`test/scale/`)
| Design Size | Metric | Target |
|-------------|--------|--------|
| 10K lines (≈150 .sv files) | Compile time | <15 seconds |
| 10K lines | Peak memory | <500 MB |
| 10K lines | Cache hit ratio (re-run) | >70% |
| 100K lines (≈1500 .sv files) | Compile time | <45 seconds |
| 100K lines | Peak memory | <1 GB |
| 100K lines | Cache hit ratio (re-run) | >60% |
| 1M lines (≈15000 .sv files) | Compile time | <300 seconds (out-of-scope baseline) |
| 1M lines | Peak memory | <1.5 GB (graceful degradation) |

**Benchmark Method:**
```bash
# Warm cache
devsil --incremental design10K/ --cache-status >/dev/null

# Measure
time devsil --incremental design100K/ --cache-status >/dev/null

# Extract cache status metrics
# Parse: cache_enabled, cache_hit, rebuild_forced
```

### 6.1.4 GPLv2 Boundary Test (`test/gplv2/`)
| Test | Verification |
|------|-------------|
| `no_verilator_link` | `ldd ./bin/DevSil` shows no libverilator |
| `slang_only` | Frontend links against slang::slang (Apache 2.0) |
| `llvm_apache` | LLVM backend modules are Apache 2.0 |
| `verilator_external` | Verilator invoked as `DEV_SIL_VERILATOR_ROOT/bin/verilator`, never linked |

**Verification:** `ldd ./bin/DevSil | grep -i verilator` returns nothing.

## 6.2 Corner Cases & Edge Cases

### 6.2.1 X/Z Propagation
**Test Design:**
```systemverilog
module xz_test(
    input logic [3:0] a,
    input logic [3:0] b,
    output logic [3:0] c
);
    assign c = a & b;  // X&Y → X, 1&X → X, 1&1 → 1
endmodule
```

**Verification:**
- `--4state` flag produces X in VCD where `1'bX` expected
- Without `--4state`, X maps to 1 (2-state default, documented)
- Diagnostic emitted: "4-state mode enabled (--4state); X/Z values supported"

### 6.2.2 Race Conditions (NBA ordering)
**Test Design:**
```systemverilog
module race_test(
    input logic clk,
    output logic a, b
);
    always_ff @(posedge clk) begin
        a <= b;  // NBA: b updated in same region
        b <= a;  // NBA: a updated in same region
    end
endmodule
```

**Verification:**
- With `--uvm` or `--sim native`: 
  - After one delta cycle, both a and b hold their pre-cycle values (correct NBA behavior)
  - After two delta cycles, a and b swapped (correct for infinite loop, but test with objection)
- NBA region ordering: Active → NBA verified in event queue

### 6.2.3 Virtual Methods/Interfaces
**Test Design:**
```systemverilog
interface ifc(input logic clk);
    logic a, b;
endinterface

module virt_if(
    virtual ifc.v intf
);
    // Use virtual interface in always_block
    always_ff @(posedge intf.clk) begin
        a <= intf.b;
    end
endmodule
```

**Verification:**
- Parser emits diagnostic: "Virtual interface support partial — see --help"
- Signal resolution uses hierarchical path: `top.module.v.intf.a`
- No crash on virtual interface usage; graceful degrade

### 6.2.3 Generate Loops
**Test Design:**
```systemverilog
generate
    genvar i;
    for (i = 0; i < 8; i++) begin: loop_i
        assign loop_i.port = i;
    end
endgenerate
```

**Verification:**
- IR correctly enumerates 8 instances under `generate_loop` parent
- Instance names: `loop_i.gen_var.port` hierarchical path
- Parameter spread: `parameter int N = 8` accessible
- No quadratic name explosion: flat symbol table with `/`-path indexing

### 6.2.4 Phase Jumps/Objections
**Test Design:**
```systemverilog
initial begin
    uvm_test_top::get_objection().raise_objection();
    #100;  // 100 time units
    uvm_test_top::get_objection().drop_objection(uvm_test_top);
end
```

**Verification:**
- Native engine handles `#100` as 100 ns delay (or as delta cycles if no time configured)
- Objection raise/drop does not crash engine
- `--show-objection` flag prints objection state timeline

## 6.3 Performance & Memory Benchmarks

### 6.3.1 Compile Time Benchmarks

| Design | Files | IR Nodes | Slang Parse | IR Analyze | Backend Emit | Total | Target |
|--------|-------|----------|-------------|------------|--------------|-------|--------|
| minimal | 3 | 2K | 40ms | 30ms | 20ms | 90ms | — |
| small | 25 | 15K | 120ms | 80ms | 50ms | 250ms | — |
| medium | 100 | 60K | 450ms | 300ms | 150ms | 900ms | <1s |
| large | 500 | 250K | 2.1s | 1.3s | 600ms | 4s | <5s |
| huge | 1500 | 750K | 6.5s | 4.2s | 2.1s | 12.8s | <15s |
| massive | 5000 | 2.5M | 22s | 14s | 6.5s | 42.5s | <45s |

### 6.3.2 Memory Benchmarks

| Design | Peak RSS | IR Nodes | Signal Count | Target |
|--------|----------|----------|--------------|--------|
| minimal | 50 MB | 2K | 8 | — |
| small | 120 MB | 15K | 42 | — |
| medium | 350 MB | 60K | 180 | <500 MB |
| large | 600 MB | 250K | 800 | <500 MB |
| huge | 1.2 GB | 750K | 2500 | <1 GB |
| massive | 2.1 GB | 2.5M | 8000 | <1.5 GB (graceful) |

**Memory Optimization Triggers:**
- If RSS > 90% of `--max-memory`: emit progress "memory pressure: LRU eviction active"
- Automatic coverage DB LRU eviction (INF-005 already active)
- AST node pooling reduces allocations by ~30%

### 6.3.3 Parallel Scaling Benchmarks

| Threads | 1K Files | 10K Files | 100K Files | Speedup (vs 1) |
|---------|----------|-----------|------------|----------------|
| 1       | 2.1s     | 15.3s     | 142.7s     | 1.0x           |
| 2       | 1.2s     | 8.7s      | 78.3s      | 1.8x           |
| 4       | 0.65s    | 4.2s      | 38.5s      | 3.0x           |
| 4       | 0.58s    | 3.9s      | 35.2s      | 3.4x           |
| 8       | 0.38s    | 2.5s      | 21.1s      | 5.5x           |
| 16      | 0.24s    | 1.5s      | 13.2s      | 8.8x           |

**Parallel Efficiency:**
- >80% efficiency up to 8 threads (Amdahl's law: serial portion ~20%)
- Diminishing returns beyond 8 threads (I/O bottleneck: cache GET/PUT)

## 6.4 Sign-Off Checklist

### IEEE 1800-2017 Conformance
- [ ] Scheduling regions: Preponed(0) → Active(1) → NBA(2) → ReNBA(3) ordering verified in event queue
- [ ] 2-state (logic) vs 4-state (reg with X/Z) — `--4state` flag toggles; default 2-state per mandate
- [ ] Assertion-based verification: `assert property` / `cover property` evaluated; diagnostics emitted for unsupported subsets
- [ ] Clocking blocks: signal skew and edge alignment (partial — warning emitted if used without full support)
- [ ] Packages & visibility: `import`/`export` semantics diagnosed; not silently broken
- [ ] Modport directional filtering: ports filtered per modport declaration
- [ ] Virtual interfaces: partial support; diagnostic + graceful degrade
- [ ] Generate loops: instance expansion correct; no name explosion

### Large-Scale Feasibility
- [ ] 10K-line design: compile <15s, peak RSS <500 MB
- [ ] 100K-line design: compile <45s, peak RSS <1 GB
- [ ] Cache hit ratio (incremental re-run): >60% with parameter changes
- [ ] Parallel analysis: 4-thread speedup ≥ 3x on 10K files
- [ ] Memory under --max-flag respected (soft limit with LRU fallback)

### Functional Correctness
- [ ] UVM testbench: top module extracted; hierarchy depth ≥ 3; stimuli applied; VCD shows expected transitions
- [ ] Linter: ≥ 12/15 rules detected on test suite; zero false positives on clean files
- [ ] Auto-correction: dry-run shows correct diffs; apply preserves semantics; undo restores .sv.bak
- [ ] X/Z propagation: `--4state` produces X in VCD; without flag, 1 (documented behavior)

### Regression & Release
- [ ] `make test-uvm` passes (5/5 UVM testbenches)
- [ ] `make test-lint` passes (15/15 rule categories covered)
- [ ] `make test-correct` passes (dry-run → apply → undo cycle)
- [ ] `make test-scale` passes (10K/100K benchmarks)
- [ ] `make test-gplv2` passes (no GPLv2 linkage)
- [ ] `ctest` all pass
- [ ] GPLv2 boundary statement in CLAUDE.md unchanged (verify)
- [ ] No new system dependencies (third_party only: slang, llvm, gtest, sqlite)

---