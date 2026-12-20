# DevSil Component Architecture & Module Contracts

> **Document purpose:** Define detailed interface contracts for each of the 9 architecture components, including data types, communication patterns, error semantics, and an interaction matrix.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `system_architecture.md` §2–§3, `execution_model.md` §1, `engine_integration.md` §2–§5

---

## 1. Interface Contract Template

Every component follows this contract structure:

| Field | Description |
|-------|-------------|
| Component ID | Unique identifier (e.g., CLI-ORCH-01) |
| Language | Implementation language |
| Primary Responsibility | One-sentence core duty |
| Public Interface | External-facing API surface |
| Inputs | What the component receives |
| Outputs | What the component returns |
| Error Semantics | How errors are communicated |
| Invariants | Runtime guarantees the component must uphold |
| Threading Model | Concurrency assumptions |
| Performance Budget | Target latency / throughput |

---

## 2. CLI Orchestrator (CLI-ORCH-01)

**Language:** Python 3.10+  
**Framework:** Typer + Click-compatible

### Public Interface

```python
# devsil/cli/main.py

from typing import Optional
from dataclasses import dataclass

@dataclass
class BuildRequest:
    sources: list[str]           # File paths to compile
    top_module: Optional[str]    # Explicit top, or None for auto-detect
    config_path: Optional[str]   # Project config file
    mode: str                    # "quick" | "performance"
    parallelism: int             # Max concurrent jobs
    cache_enabled: bool          # Enable remote/local cache

@dataclass
class SimRequest:
    binary: str                  # Path to compiled artifact
    top_module: str
    stimulus: Optional[str]      # Testbench source path
    duration_ns: Optional[int]   # Simulation end time
    waveform_output: Optional[str]  # .vcd output path
    coverage_enabled: bool

@dataclass
class BuildResult:
    exit_code: int
    status: str                  # "success" | "failed" | "cached" | "timeout"
    compilation_time_ms: float
    cache_hit: bool
    warnings: list[str]
    diagnostics: list[dict]      # Structured diagnostic objects
    artifacts: dict[str, str]    # artifact_name → path

@dataclass
class SimResult:
    exit_code: int
    status: str                  # "pass" | "fail" | "error"
    simulation_time_ns: int
    wall_clock_ms: float
    vcd_path: Optional[str]
    coverage_data: dict        # Coverage stub data
    assertions_triggered: int
    assertions_failed: int
```

### Commands

| Command | Signature | Purpose |
|---------|-----------|---------|
| `devsil compile` | `compile(sources: list[str], top: str, mode: str)` | Parse + emit IR + compile to object |
| `devsil sim` | `sim(binary: str, top: str, tb: str, waveform: str)` | Execute simulation |
| `devsil build` | `build(project_dir: str, parallel: int)` | Full pipeline build with dependency graph |
| `devsil regression` | `regression(test_dir: str, parallel: int)` | Run test suite |
| `devsil report` | `report(results_dir: str, format: str)` | Generate HTML/JSON report |
| `devsil profile` | `profile(binary: str, top: str, trace: bool)` | Timing/profile trace |

### Error Semantics
- Exit code 0 = success; non-zero = failure
- All machine-parseable output emitted as structured JSON to stdout
- Human-readable progress streamed to stderr
- Diagnostic objects contain: `severity` (error/warning/info), `source_loc` (file:line:col), `message`, `code`

### Invariants
- Never perform compilation or simulation directly; always delegate to orchestration services
- JSON log stream is valid JSON on every line when `--json-log` flag set
- Progress reporting never exceeds one line per stage transition

---

## 3. Slang Frontend Adapter (HDL-FRONTEND-01)

**Language:** C++20  
**Dependency:** libslang shared/static library

### Public Interface

```cpp
// src/frontend/adapter.h
#pragma once
#include <string>
#include <vector>
#include <memory>

struct SourceLocation {
    std::string file;
    uint32_t line;
    uint32_t column;
};

struct Diagnostic {
    enum class Severity { Error, Warning, Info };
    Severity severity;
    SourceLocation loc;
    std::string message;
    std::string code;
};

struct ParseResult {
    bool success;
    std::vector<Diagnostic> diagnostics;
    // Opaque handle to AST — only valid within this process lifetime
    void* ast_handle;        // slang::ast::Compilation*
    std::string entry_point; // Top-level module name, if detectable
};

class ISlangAdapter {
public:
    virtual ~ISlangAdapter() = default;
    virtual ParseResult parse(
        const std::vector<std::string>& source_files,
        const std::vector<std::string>& include_paths,
        const std::vector<std::string>& defines
    ) = 0;
    virtual std::string get_version() const = 0;
};
```

### Inputs
- Vector of source file paths
- Include search paths
- Preprocessor defines

### Outputs
- `ParseResult` with diagnostics and opaque AST handle

### Error Semantics
- Slang exceptions caught at boundary and re-thrown as structured `Diagnostic` objects
- Fatal parser errors produce `ParseResult{success=false, diagnostics=[...]}`
- Warnings do NOT prevent processing — all diagnostics collected and returned

### Invariants
- One `ISlangAdapter` instance per parse invocation (stateless across calls)
- AST handle becomes invalid after `ParseResult` is destroyed — caller must consume before destruction
- Source location information preserved exactly from original SV source

---

## 4. IR Layer (IR-CORE-01)

**Language:** C++20  
**No external dependencies (pure self-hosted)**

### Public Interface

```cpp
// src/compiler/ir.h
#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <variant>

// --- Value types ---
enum class DataType {
    Logic, Net, Integer, Real, Time,
    BitVector, // parameterized width
    Aggregate, // struct/union
    Void
};

struct SignalDef {
    std::string name;
    DataType type;
    int width;          // -1 for unbounded
    std::string default_value;
    bool is_const;
};

struct PortDef {
    std::string name;
    DataType type;
    int width;
    enum Dir { Input, Output, Inout } direction;
};

struct ParameterDef {
    std::string name;
    std::string value;  // Evaluated constant expression
    std::string type;
};

// --- Procedural block representations ---
enum class BlockType { Initial, AlwaysComb, AlwaysFF, EventControlled };

struct ProceduralBlock {
    BlockType type;
    std::vector<std::string> sensitivity_list;  // For event-controlled blocks
    std::string body_ir;  // Lightweight IR representation (future MLIR)
    SourceLocation loc;
};

// --- Module representation ---
struct InstanceDef {
    std::string name;
    std::string module_ref;
    std::unordered_map<std::string, std::string> port_bindings; // port → signal
    std::unordered_map<std::string, std::string> param_bindings; // param → value
};

struct IRModule {
    std::string name;
    SourceLocation def_loc;
    std::vector<ParameterDef> parameters;
    std::vector<PortDef> ports;
    std::vector<SignalDef> signals;
    std::vector<ProceduralBlock> procedural_blocks;
    std::vector<InstanceDef> instances;
    std::unordered_map<std::string, IRModule*> child_modules; // hierarchy map
};

// --- Compilation unit ---
struct CompileUnit {
    std::string id;               // Content-addressed hash
    std::unordered_map<std::string, IRModule> modules;
    std::string top_module_name;
    std::vector<Diagnostic> diagnostics;
};
```

### Inputs
- Parsed AST from HDL-FRONTEND-01
- Module resolution hints (top-level name)

### Outputs
- `CompileUnit` containing flattened module graph

### Error Semantics
- Semantic violations produce `Diagnostic` objects embedded in CompileUnit
- Unresolvable references flagged during elaboration phase
- Unsupported features produce hard errors that halt compilation

### Invariants
- All hierarchical names preserved as strings; no symbol-table renumbering
- Multi-file designs maintain source location metadata for cross-module references
- Parameter evaluation deferred to compilation phase (not in MVP)

### Performance Budget
- Elaboration under 5 seconds for designs up to 100k LOC
- Memory bounded to <2 GiB for equivalent designs

---

## 5. Compiler Backend (COMP-BACKEND-01)

**Language:** C++20  
**Dependencies:** LLVM 17+ (static link)

### Public Interface

```cpp
// src/compiler/backend.h
#pragma once
#include "ir.h"
#include <string>
#include <vector>

struct CompileOptions {
    std::string target_triple;    // e.g., "x86_64-pc-linux-gnu"
    int opt_level;                // 0, 1, 2, 3
    std::string mode;             // "quick" | "performance"
    bool enable_debug;            // Emit debug info
    std::string compat_mode;      // "" | "verilator" — if non-empty, use subprocess
};

struct CompileRequest {
    CompileUnit ir;
    CompileOptions options;
    std::string workdir;          // Where to write intermediate files
};

struct CompileResponse {
    enum class Status { Success, Failed, CacheHit, NotImplemented };
    Status status;
    std::string object_file;      // Path to generated .o
    std::string so_file;          // Path to shared library (for runtime loading)
    std::vector<Diagnostic> diagnostics;
    double elapsed_ms;
};

class IBackendEmitter {
public:
    virtual ~IBackendEmitter() = default;
    virtual CompileResponse compile(const CompileRequest& req) = 0;
    virtual std::string get_backend_name() const = 0;
};
```

### Inputs
- `CompileRequest` with IR module graph and compilation options

### Outputs
- Compiled native object/shared-library file
- Diagnostics from code generation

### Error Semantics
- LLVM errors converted to structured `Diagnostic` objects
- Subprocess failures (Verilator compat mode) reported with command + stderr capture
- Unknown IR constructs produce hard compile errors

### Invariants
- Output is position-independent code (PIC) for dynamic loading by runtime
- Symbol naming convention: `devsil_<module>_<instance>` to avoid collisions
- Verilator compatibility mode never links against any GPL code

---

## 6. Simulation Runtime (SIM-RUNTIME-01)

**Language:** C++20  
**No external dependencies**

### Public Interface

```cpp
// src/runtime/engine.h
#pragma once
#include "ir.h"
#include <string>
#include <functional>
#include <cstdint>

struct WaveformEvent {
    uint64_t timestamp_ns;
    std::string signal_hierarchical_name;
    std::string value;
    SourceLocation change_origin;
};

struct SimConfig {
    std::string top_module;
    std::string stimulus_source;  // Testbench or inline drives
    uint64_t duration_ns;         // 0 = run until event queue empty
    std::string waveform_output;  // Output VCD path
    bool coverage_enabled;
    double wall_timeout_sec;      // 0 = no timeout
};

struct SimResult {
    enum class Status { Pass, Fail, Error, Timeout, InfiniteLoop };
    Status status;
    uint64_t final_time_ns;
    size_t total_events_processed;
    size_t delta_cycles_exercised;
    std::string vcd_path;
    // Coverage stub data
    struct CoverageStub {
        double line_coverage_pct;
        double toggle_coverage_pct; // placeholder
    } coverage;
};

using WaveformCallback = std::function<void(const WaveformEvent&)>;
using SimObserver = std::function<void(uint64_t ns, const char* region)>;

class ISimulationEngine {
public:
    virtual ~ISimulationEngine() = default;
    virtual void load_binary(const std::string& so_path) = 0;
    virtual void set_waveform_callback(WaveformCallback cb) = 0;
    virtual void set_observer(SimObserver cb) = 0;
    virtual SimResult run(const SimConfig& config) = 0;
    virtual void stop() = 0;  // Abort current simulation
};
```

### Inputs
- Compiled shared-object library path
- Stimulus/testbench configuration
- Simulation parameters (duration, output paths)

### Outputs
- `SimResult` with pass/fail status, timing metrics, coverage stubs
- Side-effect: VCD file written via callback

### Error Semantics
- Delta-cycle infinite loop detected → `Status::InfiniteLoop`
- Wall-clock timeout → `Status::Timeout`
- Assertion failure → `Status::Fail` with assertion details
- Runtime exception → `Status::Error` with backtrace (if available)

### Invariants
- Deterministic execution order guaranteed (single-threaded)
- Signal values remain stable between deltas — no mid-region mutation
- Event queue always processes events in `(time, region, sequence)` order
- Waveform callback fired for every signal value change

### Performance Budget
- Startup (load + init): <3 seconds
- 1M-event simulation: <30 seconds wall clock (target)
- Peak memory: ≤2× equivalent Verilator measurement

---

## 7. Cache Service (BUILD-CACHE-01)

**Language:** Rust 1.70+  
**Dependencies:** axum, serde, sled

### HTTP API Schema

```rust
// crates/cache-service/src/api.rs (pseudo-API definition)

#[derive(Deserialize)]
pub struct CachePutRequest {
    pub key: String,           // SHA-256 content hash
    pub value: Vec<u8>,        // Serialized artifact
    pub metadata: serde_json::Value, // Compile options hash, timestamps, etc.
}

#[derive(Serialize)]
pub struct CachePutResponse {
    pub stored: bool,          // true if written (false = already present)
    pub size_bytes: u64,
}

#[derive(Deserialize)]
pub struct CacheGetRequest {
    pub key: String,
}

#[derive(Serialize)]
pub struct CacheGetResponse {
    pub found: bool,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub value: Option<Vec<u8>>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub metadata: Option<serde_json::Value>,
}

#[derive(Deserialize)]
pub struct CacheDeleteRequest {
    pub key: String,
}

#[derive(Serialize)]
pub struct CacheDeleteResponse {
    pub deleted: bool,
}
```

### Endpoints

| Method | Path | Purpose |
|--------|------|---------|
| PUT | `/cache/artifacts` | Store compiled artifact |
| GET | `/cache/artifacts/{key}` | Retrieve artifact |
| DELETE | `/cache/artifacts/{key}` | Invalidate specific key |
| POST | `/cache/cleanup` | Trigger LRU eviction |
| GET | `/health` | Health check (pong) |

### Communication Pattern
- Unix domain socket HTTP server (`axum`)
- Request/response serialized as JSON
- Binary payload transferred as raw bytes in request body
- No authentication in MVP (CI-environment only)

### Invariants
- LRU eviction triggers when total store size exceeds configured limit
- Atomic commit: artifact fully written before marking as available
- No corruption propagation: corrupted entries evicted on read failure
- Concurrency safe: `RwLock` protects sled database access

### Performance Budget
- Cache lookup latency: <1 ms p99
- Cache write latency: <10 ms (depends on artifact size)
- Eviction pass: completes within 1 second for typical workloads

---

## 8. Build Service (BUILD-SVC-01)

**Language:** C++20  
**Dependencies:** Http client (to BUILD-CACHE-01), frontends, compilers

### Public Interface

```cpp
// src/build/service.h
#pragma once
#include "frontend/adapter.h"
#include "compiler/backend.h"
#include <string>
#include <vector>
#include <unordered_map>

struct EngineJob {
    std::string job_id;
    std::vector<std::string> inputs;       // Source files
    std::vector<std::string> dependencies; // Other job IDs
    std::string action;                     // "parse" | "compile"
    CompileRequest compile_req;             // Filled for compile action
    std::string output_path;
    double enqueue_time_ms;
    double start_time_ms;
    double finish_time_ms;
    enum class Status { Pending, Running, Completed, Failed, Cached } status;
};

struct BuildPlan {
    std::vector<EngineJob> jobs;
    std::unordered_map<std::string, std::vector<std::string>> adjacency_list;
    int max_parallelism;
};

struct BuildResult {
    enum class Status { Success, Failed, Cached, TimedOut };
    Status status;
    std::vector<EngineJob> completed_jobs;
    std::vector<Diagnostic> diagnostics;
    double total_wall_clock_ms;
    double total_compile_cpu_ms;
    size_t cache_hits;
    size_t cache_misses;
    std::string top_binary;
};

class IBuildService {
public:
    virtual ~IBuildService() = default;
    virtual BuildPlan construct_plan(
        const std::vector<std::string>& sources,
        const std::string& top_module,
        const CompileOptions& options,
        int max_parallelism
    ) = 0;
    virtual BuildResult execute(const BuildPlan& plan) = 0;
};
```

### Inputs
- Source file list
- Top module designation
- Compilation options
- Parallelism setting

### Outputs
- `BuildResult` with timing instrumentation and artifact paths

### Error Semantics
- Any single job failure halts the entire build (no partial results)
- Cache miss does not constitute failure — triggers recompilation
- Deadlock detection in dependency graph produces explicit error

### Invariants
- Dependency graph is a DAG — cycles rejected before execution
- Jobs with all dependencies satisfied are eligible for parallel execution
- Cache check performed before each job before invoking frontend/backend
- Timing instrumentation recorded for every job stage

---

## 9. Waveform Generator (WAVEGEN-01)

**Language:** C++20  
**No external dependencies**

### Public Interface

```cpp
// src/runtime/waveform.h
#pragma once
#include <string>
#include <vector>
#include <fstream>

struct WaveformEvent {
    uint64_t timestamp_ns;
    std::string signal_name;     // Hierarchical: top.inst.signal
    std::string value;
};

class IWaveformWriter {
public:
    virtual ~IWaveformWriter() = default;
    virtual bool open(const std::string& filepath) = 0;
    virtual void write_header(
        const std::vector<std::string>& signal_declarations
    ) = 0;
    virtual void write_event(const WaveformEvent& event) = 0;
    virtual void write_changes(
        const std::vector<WaveformEvent>& events
    ) = 0;
    virtual bool close() = 0;
};
```

### Inputs
- Signal declarations (hierarchical names, widths)
- Timestamped signal value changes

### Outputs
- `.vcd` file conforming to IEEE 1364 VCD specification

### Invariants
- Timestamps monotonically increasing — out-of-order events buffered and sorted
- Signal names formatted consistently with design hierarchy
- File buffer flushed periodically (every 1024 events) to limit memory footprint
- Maximum VCD file size enforced (default 500 MB); oversized files truncated with warning

---

## 10. Test Framework (TEST-FRAME-01)

**Language:** Python 3.10+  
**Dependencies:** pytest, cocotb

### Public Interface

```python
# devsil/test_framework/__init__.py

from dataclasses import dataclass
from pathlib import Path
from typing import Optional

@dataclass
class TestConfig:
    simulator_bin: str                        # Path to devsil binary
    top_module: str                           # Top-level module
    testbench_dir: Path                       # Directory containing testbenches
    sim_args: Optional[list[str]] = None      # Additional simulator flags
    timeout_s: float = 60.0                   # Per-test timeout

@dataclass
class TestResult:
    test_name: str
    passed: bool
    duration_s: float
    stdout: str                               # Captured simulator stdout
    stderr: str                               # Captured simulator stderr
    vcd_path: Optional[Path] = None
    assertions_triggered: int = 0
    assertions_failed: int = 0

def devsil_simulate(
    config: TestConfig,
    stimulus_path: Path,
    duration_ns: int
) -> TestResult:
    """Run a single simulation and return result."""
    ...

def run_testbench(
    config: TestConfig,
    test_name: str
) -> TestResult:
    """Launch cocotb testbench against simulator."""
    ...

def aggregate_results(
    results: list[TestResult],
    output_dir: Path
) -> dict:
    """Aggregate test results into summary report."""
    ...
```

### Inputs
- Test suite directory with Python test files
- Simulator binary path
- Cocotb configuration

### Outputs
- `TestResult` per test case
- Aggregated pytest XML report
- Optional VCD waveforms per failing test

### Error Semantics
- Simulator exit code ≠ 0 → `passed=False` with stderr captured
- Timeout exceeded → `passed=False`, `duration_s=config.timeout_s`
-cocotb assertion failure → `assertions_failed` incremented
- Missing testbench → raised as `FileNotFoundError` before launch

### Invariants
- Each test runs in isolated subprocess — no state leakage between tests
- Simulator binary remains MIT-licensed; cocotb LGPL applies only to test process
- VCD files cleaned up after test unless `--keep-waves` flag set

---

## 11. Interaction Matrix

| From \ To | CLI-ORCH-01 | HDL-FRONTEND-01 | IR-CORE-01 | COMP-BACKEND-01 | SIM-RUNTIME-01 | BUILD-CACHE-01 | BUILD-SVC-01 | WAVEGEN-01 | TEST-FRAME-01 |
|-----------|-------------|-----------------|------------|-----------------|----------------|----------------|--------------|------------|---------------|
| CLI-ORCH-01 | — | Calls | — | — | Calls | Queries | Own | — | Calls |
| HDL-FRONTEND-01 | Receives call | — | Returns AST | — | — | — | Receives call | — | — |
| IR-CORE-01 | — | Receives AST | — | Returns IR | — | — | Receives IR | — | — |
| COMP-BACKEND-01 | — | — | Receives IR | — | Returns SO | Stores artifact | Receives request | — | — |
| SIM-RUNTIME-01 | — | — | — | Receives SO | — | — | Receives binary | Writes events | Receives binary |
| BUILD-CACHE-01 | Queries | — | — | Stores/retrieves | Retrieves | — | Queries/stores | — | — |
| BUILD-SVC-01 | Own | Calls | Calls | Calls | Calls | Queries | — | — | Calls |
| WAVEGEN-01 | — | — | — | — | Writes to | — | — | — | Reads output |
| TEST-FRAME-01 | — | — | — | — | Launches | — | Calls | Reads VCD | — |

**Legend:**
- **Calls** = Direct function/method invocation
- **Queries** = HTTP request (REST)
- **Receives** = Callback from upstream
- **Writes to** = Side-effect write
- **Own** = Internal processing

---

## 12. Cross-Cutting Concerns

### Logging
All components log structured JSON to stderr when `DEVSIL_LOG=1`:
```json
{"ts": "2026-01-15T10:30:00Z", "component": "HDL-FRONTEND-01", "level": "info", "msg": "Parsing 3 source files", "files": ["a.sv", "b.sv", "tb.sv"]}
```

### Diagnostics Sharing
Diagnostics flow from frontend through IR to build service with full source-location preservation. No semantic information lost between layers.

### Resource Limits
Each component enforces its own guardrail:
- Frontend: 4 GiB memory cap per parse
- IR: 10-second elaboration timeout per module
- Backend: 60-second compilation timeout per job
- Runtime: 1M max delta cycles, 60s wall-clock
- Cache: configurable disk quota with LRU

---

*Status: PROPOSED — Component contracts locked for MVP. Changes require Architect review per ECC process.*
