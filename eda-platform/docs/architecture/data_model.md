# DevSil Data Model

> **Document purpose:** Define the canonical entity model for all domain objects in the DevSil system — projects, sources, modules, instances, signals, compilation units, build sessions, and simulation runs.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `system_architecture.md` §2, `component_architecture.md` §4 (IR-CORE-01), plan Task 4

---

## 1. Entity Relationship Diagram

```mermaid
erDiagram
    EDA_PROJECT ||--o{ SOURCE_FILE : contains
    EDA_PROJECT ||--o{ BUILD_CONFIG : has
    EDA_PROJECT ||--o{ SIMULATION_CONFIG : has
    EDA_PROJECT ||--o{ MODULE : defines
    SOURCE_FILE ||--o{ MODULE : "defines ≥0"
    SOURCE_FILE ||--o{ COMPILE_UNIT : "produces"
    MODULE ||--o{ PORT : has
    MODULE ||--o{ PARAMETER : has
    MODULE ||--o{ SIGNAL : has
    MODULE ||--o{ INSTANCE : instantiates
    INSTANCE }o--|| PORT_BINDING : binds
    INSTANCE }o--o| MODULE : "references type"
    PORT_BINDING ||--|| SIGNAL : resolves_to
    DESIGN_HIERARCHY ||--o{ DESIGN_HIERARCHY : "contains child"
    DESIGN_HIERARCHY }o--|| MODULE : "rooted at"
    BUILD_SESSION ||--o{ ENGINE_JOB : contains
    ENGINE_JOB ||--|| COMPILE_UNIT : "produces"
    ENGINE_JOB ||--o{ DIAGNOSTIC : records
    SIMULATION_RUN ||--o{ WAVEFORM_EVENT : generates
    SIMULATION_RUN ||--|| SIMULATION_CONFIG : uses
    TEST_RUN ||--|| SIMULATION_RUN : executes_against
    TEST_RUN ||--o{ DIAGNOSTIC : records
```

*Diagram source: `docs/architecture/diagrams/data_model.mmd`*

---

## 2. Core Entities

### 2.1 EDA_PROJECT

Represents a single RTL project under management.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique project identifier |
| `name` | VARCHAR(256) | NOT NULL, UNIQUE | Human-readable project name |
| `path` | TEXT | NOT NULL, UNIQUE | Absolute filesystem path to project root |
| `created_at` | TIMESTAMP | NOT NULL, DEFAULT NOW() | Project creation time |
| `updated_at` | TIMESTAMP | NOT NULL, DEFAULT NOW() | Last modification time |
| `language_standards` | JSON | NOT NULL, DEFAULT `["sv"]` | Array of language standards supported |
| `config_id` | UUID | FK → `build_configs.id` | Default build configuration |

**Invariants:**
- Each project maps to exactly one filesystem root
- No two projects may share the same `path`
- `language_standards` must contain at least one of `{"v", "sv", "vh"}"`

---

### 2.2 SOURCE_FILE

Individual HDL source file belonging to a project.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique file identifier |
| `project_id` | UUID | FK → `eda_projects.id`, NOT NULL | Owning project |
| `relative_path` | TEXT | NOT NULL | Path relative to project root |
| `absolute_path` | TEXT | NOT NULL, UNIQUE | Canonical absolute path |
| `language` | ENUM | NOT NULL | `"verilog"` \| `"systemverilog"` \| `"mixed"` |
| `content_hash` | CHAR(64) | NOT NULL | SHA-256 of file contents |
| `last_modified` | TIMESTAMP | NOT NULL | File system mtime at last scan |
| `size_bytes` | BIGINT | NOT NULL | File size on disk |

**Index:** `(project_id, content_hash)` for incremental rebuild detection  
**Index:** `(absolute_path)` for uniqueness guarantee

**Invariants:**
- Content hash changes trigger recompilation of all dependent compile units
- Language enum must match file extension heuristic (`*.v`, `*.sv`)

---

### 2.3 MODULE

A compiled module within the IR hierarchy. Represents a single Verilog/SystemVerilog module definition.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique module identifier |
| `project_id` | UUID | FK → `eda_projects.id`, NOT NULL | Owning project |
| `name` | VARCHAR(256) | NOT NULL | Module name as declared in source |
| `source_file_id` | UUID | FK → `source_files.id` | Source file containing declaration |
| `def_line` | INTEGER | NOT NULL | Line number of `module` keyword |
| `is_top` | BOOLEAN | NOT NULL, DEFAULT false | Whether this is the design top |
| `parameter_count` | INTEGER | NOT NULL, DEFAULT 0 | Number of parameter declarations |
| `port_count` | INTEGER | NOT NULL, DEFAULT 0 | Number of port declarations |
| `instance_count` | INTEGER | NOT NULL, DEFAULT 0 | Number of child instances |
| `ir_fingerprint` | TEXT | NULLABLE | Opaque IR serialization hash |

**Invariants:**
- Module names unique within a project (no duplicate definitions)
- Exactly one module per project marked as `is_top = true`

---

### 2.4 PORT

A named port on a MODULE.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique port identifier |
| `module_id` | UUID | FK → `modules.id`, NOT NULL | Parent module |
| `name` | VARCHAR(256) | NOT NULL | Port name |
| `direction` | ENUM | NOT NULL | `"input"` \| `"output"` \| `"inout"` |
| `width_min` | INTEGER | NOT NULL | Minimum bit width (-1 = unbounded) |
| `width_max` | INTEGER | NOT NULL | Maximum bit width (-1 = unbounded) |
| `is_signed` | BOOLEAN | NOT NULL, DEFAULT false | Signedness flag |
| `default_binding` | TEXT | NULLABLE | Default port binding expression |

---

### 2.5 PARAMETER

A parameter (generic) declaration on a MODULE.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique parameter identifier |
| `module_id` | UUID | FK → `modules.id`, NOT NULL | Parent module |
| `name` | VARCHAR(256) | NOT NULL | Parameter name |
| `default_value` | TEXT | NOT NULL | Evaluated default value string |
| `type_string` | VARCHAR(64) | NOT NULL | Parameter type ("integer", "real", etc.) |
| `is_localparam` | BOOLEAN | NOT NULL, DEFAULT false | Localparam vs parameter |

---

### 2.6 SIGNAL

A net or variable declared within a MODULE scope.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique signal identifier |
| `module_id` | UUID | FK → `modules.id`, NOT NULL | Declaring module |
| `name` | VARCHAR(256) | NOT NULL | Signal name |
| `kind` | ENUM | NOT NULL | `"wire"` \| `"reg"` \| `"logic"` \| `"net"` |
| `width_min` | INTEGER | NOT NULL | Minimum width |
| `width_max` | INTEGER | NOT NULL | Maximum width |
| `has_multiple_drivers` | BOOLEAN | NOT NULL, DEFAULT false | Tri-state / wired-OR indicator |
| `hierarchical_name` | TEXT | NOT NULL | Fully-qualified name (e.g., `top.u_inst.signal`) |

**Index:** `(module_id, hierarchical_name)` for lookup during simulation

---

### 2.7 INSTANCE

An instantiation of a MODULE within another MODULE.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique instance identifier |
| `parent_module_id` | UUID | FK → `modules.id`, NOT NULL | Module containing this instance |
| `module_ref_id` | UUID | FK → `modules.id`, NOT NULL | Referenced module type |
| `instance_name` | VARCHAR(256) | NOT NULL | Instance label in source |
| `source_location_id` | UUID | FK → `source_locations.id` | AST source location |

**Invariants:**
- `module_ref_id` must reference an existing module in the same project
- Duplicate `(parent_module_id, instance_name)` combinations rejected

---

### 2.8 PORT_BINDING

A connection between an INSTANCE port and a SIGNAL.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique binding identifier |
| `instance_id` | UUID | FK → `instances.id`, NOT NULL | Instance being bound |
| `port_id` | UUID | FK → `ports.id`, NOT NULL | Port on the instance |
| `signal_id` | UUID | FK → `signals.id`, NOT NULL | Driving/resolved signal |
| `binding_expression` | TEXT | NOT NULL | Original source expression text |

**Invariants:**
- Every instance port must have exactly one binding (explicit or implicit)
- Binding expression text preserved for diagnostic reporting

---

### 2.9 COMPILE_UNIT

An atomic unit of compilation, keyed by content hash of inputs. Produced by IR-CORE-01 + COMP-BACKEND-01.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique compile unit identifier |
| `input_hash` | CHAR(64) | NOT NULL, UNIQUE | SHA-256 of all input sources + options |
| `object_file_path` | TEXT | NOT NULL | Path to generated .o file |
| `shared_library_path` | TEXT | NULLABLE | Path to generated .so (for runtime) |
| `ir_serialization` | BLOB | NULLABLE | Serialized IR for cache storage |
| `compiler_version` | VARCHAR(64) | NOT NULL | LLVM/Slang version used |
| `compile_options_hash` | CHAR(64) | NOT NULL | Hash of CompileOptions struct |
| `status` | ENUM | NOT NULL | `"pending"` \| `"compiling"` \| `"completed"` \| `"failed"` \| `"cached"` |
| `created_at` | TIMESTAMP | NOT NULL | Compilation completion time |
| `elapsed_ms` | BIGINT | NOT NULL | Wall-clock compilation time |

**Index:** `(input_hash)` — primary cache lookup key  
**Index:** `(status, created_at)` — for stale-unit cleanup

---

### 2.10 DESIGN_HIERARCHY

Tree structure representing module containment relationships for elaboration.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique hierarchy node identifier |
| `module_id` | UUID | FK → `modules.id`, NOT NULL | Module at this level |
| `parent_id` | UUID | FK → `design_hierarchy.id`, NULLABLE | Parent hierarchy node |
| `depth` | INTEGER | NOT NULL | Tree depth (0 = top) |
| `instance_id` | UUID | FK → `instances.id` | Corresponding instance, if not root |

**Index:** `(module_id)` for tree traversal  
**Unique constraint:** `(parent_id, instance_id)` prevents duplicate children

**Invariants:**
- Root node has `parent_id IS NULL`
- Tree depth bounded by design complexity; no cycles enforced via FK self-reference constraints

---

### 2.11 BUILD_CONFIG

Build-time configuration parameters for a project.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique config identifier |
| `project_id` | UUID | FK → `eda_projects.id`, NOT NULL | Owning project |
| `name` | VARCHAR(128) | NOT NULL | Config profile name |
| `opt_level` | INTEGER | NOT NULL, CHECK ≥ 0 | Optimization level (0–3) |
| `mode` | ENUM | NOT NULL | `"quick"` \| `"performance"` |
| `max_parallelism` | INTEGER | NOT NULL, DEFAULT 4 | Concurrent job limit |
| `enable_debug` | BOOLEAN | NOT NULL, DEFAULT false | Emit debug symbols |
| `cache_enabled` | BOOLEAN | NOT NULL, DEFAULT true | Use remote cache |
| `compat_mode` | VARCHAR(64) | NULLABLE | `"verilator"` if enabled |

---

### 2.12 SIMULATION_CONFIG

Simulation run configuration for a project.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique config identifier |
| `project_id` | UUID | FK → `eda_projects.id`, NOT NULL | Owning project |
| `name` | VARCHAR(128) | NOT NULL | Config profile name |
| `top_module_id` | UUID | FK → `modules.id`, NOT NULL | Top-level module |
| `testbench_source_ids` | JSON | NOT NULL | Array of source_file_ids |
| `duration_ns` | BIGINT | NOT NULL, DEFAULT 0 | Simulation duration (0 = until idle) |
| `waveform_output_path` | TEXT | NULLABLE | Output VCD file path template |
| `coverage_enabled` | BOOLEAN | NOT NULL, DEFAULT false | Enable coverage stubs |
| `wall_timeout_s` | REAL | NOT NULL, DEFAULT 60.0 | Simulation wall-clock timeout |
| `sim_args` | TEXT | NULLABLE | Additional simulator flags |

---

### 2.13 BUILD_SESSION

A single invocation of the build service, grouping multiple compile units.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique session identifier |
| `project_id` | UUID | FK → `eda_projects.id`, NOT NULL | Owning project |
| `build_config_id` | UUID | FK → `build_configs.id`, NOT NULL | Active build config |
| `trigger` | ENUM | NOT NULL | `"manual"` \| `"ci"` \| `"watch"` |
| `status` | ENUM | NOT NULL | `"running"` \| `"success"` \| `"failed"` \| `"timeout"` |
| `started_at` | TIMESTAMP | NOT NULL | Session start time |
| `finished_at` | TIMESTAMP | NULLABLE | Session end time |
| `total_elapsed_ms` | BIGINT | NULLABLE | End-to-end wall clock |
| `cache_hits` | INTEGER | NOT NULL, DEFAULT 0 | Cached compile units |
| `cache_misses` | INTEGER | NOT NULL, DEFAULT 0 | Recompile events |
| `triggering_user` | VARCHAR(256) | NULLABLE | CI job ID or username |

---

### 2.14 ENGINE_JOB

Individual compilation or analysis job within a BUILD_SESSION.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique job identifier |
| `session_id` | UUID | FK → `build_sessions.id`, NOT NULL | Parent session |
| `compile_unit_id` | UUID | FK → `compile_units.id`, NULLABLE | Associated compile unit |
| `action` | ENUM | NOT NULL | `"parse"` \| `"elaborate"` \| `"compile"` \| `"link"` |
| `input_hashes` | JSON | NOT NULL | SHA-256 hashes of input files |
| `dependency_job_ids` | JSON | NOT NULL | Array of prerequisite job IDs |
| `status` | ENUM | NOT NULL | `"pending"` \| `"queued"` \| `"running"` \| `"done"` \| `"failed"` |
| `enqueue_time_ms` | REAL | NOT NULL | Time spent in queue |
| `run_time_ms` | REAL | NOT NULL | Actual CPU time |
| `error_message` | TEXT | NULLABLE | Failure reason, if any |

---

### 2.15 DIAGNOSTIC

Structured error/warning/info emitted by any component.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique diagnostic identifier |
| `severity` | ENUM | NOT NULL | `"error"` \| `"warning"` \| `"info"` |
| `code` | VARCHAR(32) | NOT NULL | Diagnostic code (e.g., `SV-PARSE-001`) |
| `message` | TEXT | NOT NULL | Human-readable message |
| `source_file_id` | UUID | FK → `source_files.id`, NULLABLE | Related source file |
| `line` | INTEGER | NULLABLE | Source line (1-indexed) |
| `column` | INTEGER | NULLABLE | Source column (1-indexed) |
| `related_job_id` | UUID | FK → `engine_jobs.id`, NULLABLE | Associated engine job |
| `related_session_id` | UUID | FK → `build_sessions.id`, NULLABLE | Associated build session |
| `created_at` | TIMESTAMP | NOT NULL | When diagnostic was recorded |

**Index:** `(severity, created_at DESC)` for recent errors view  
**Index:** `(related_session_id)` for session diagnostics

---

### 2.16 SIMULATION_RUN

A single execution of the simulation runtime.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique run identifier |
| `project_id` | UUID | FK → `eda_projects.id`, NOT NULL | Owning project |
| `simulation_config_id` | UUID | FK → `simulation_configs.id`, NOT NULL | Active sim config |
| `compile_unit_id` | UUID | FK → `compile_units.id`, NOT NULL | Compiled artifact used |
| `status` | ENUM | NOT NULL | `"running"` \| `"pass"` \| `"fail"` \| `"error"` \| `"timeout"` \| `"infinite_loop"` |
| `start_time_ns` | BIGINT | NOT NULL | Simulation epoch start |
| `final_time_ns` | BIGINT | NOT NULL | Simulation end time |
| `total_events` | BIGINT | NOT NULL | Events processed |
| `delta_cycles` | BIGINT | NOT NULL | Total delta cycles |
| `wall_clock_ms` | BIGINT | NOT NULL | Real elapsed time |
| `vcd_path` | TEXT | NULLABLE | Generated VCD file path |
| `stdout_capture` | TEXT | NULLABLE | Captured stdout |
| `stderr_capture` | TEXT | NULLABLE | Captured stderr |

---

### 2.17 WAVEFORM_EVENT

Individual signal transition captured during simulation.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique event identifier |
| `simulation_run_id` | UUID | FK → `simulation_runs.id`, NOT NULL | Parent run |
| `timestamp_ns` | BIGINT | NOT NULL | Simulation time of change |
| `signal_hierarchical_name` | TEXT | NOT NULL | Fully-qualified signal path |
| `value` | TEXT | NOT NULL | New signal value (binary/string) |
| `source_loc_file` | VARCHAR(512) | NULLABLE | Originating source file |
| `source_loc_line` | INTEGER | NULLABLE | Originating source line |

**Index:** `(simulation_run_id, timestamp_ns)` for chronological playback  
**Index:** `(signal_hierarchical_name)` for signal-specific queries

**Note:** In MVP, waveform events are written directly to VCD file and only summaries stored here. Full per-event storage gated behind Q3 spike.

---

### 2.18 TEST_RUN

A single test case execution within the verification framework.

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique test run identifier |
| `simulation_run_id` | UUID | FK → `simulation_runs.id`, NOT NULL | Associated sim run |
| `test_name` | VARCHAR(512) | NOT NULL | Test function/method name |
| `test_file` | TEXT | NOT NULL | Python test file path |
| `passed` | BOOLEAN | NOT NULL | Overall pass/fail |
| `duration_s` | REAL | NOT NULL | Test wall-clock duration |
| `assertions_triggered` | INTEGER | NOT NULL, DEFAULT 0 | HVL assertions fired |
| `assertions_failed` | INTEGER | NOT NULL, DEFAULT 0 | HVL assertion failures |
| `cocotb_result_xml` | TEXT | NULLABLE | pytest XML report fragment path |
| `created_at` | TIMESTAMP | NOT NULL | Test completion time |

---

### 2.19 SOURCE_LOCATION

Shared source location metadata table (avoids duplication across entities).

| Field | Type | Constraints | Description |
|-------|------|-------------|-------------|
| `id` | UUID v4 | PK, NOT NULL | Unique location identifier |
| `file_id` | UUID | FK → `source_files.id`, NOT NULL | Source file |
| `line` | INTEGER | NOT NULL | 1-indexed line number |
| `column` | INTEGER | NOT NULL | 1-indexed column number |
| `end_line` | INTEGER | NULLABLE | End line (for ranges) |
| `end_column` | INTEGER | NULLABLE | End column |

---

## 3. SQLite Migration Schema

The canonical DDL for the MVP schema (SQLite-compatible):

```sql
-- Migration: 001_initial_schema.sql

CREATE TABLE eda_projects (
    id TEXT PRIMARY KEY,
    name TEXT NOT NULL UNIQUE,
    path TEXT NOT NULL UNIQUE,
    created_at TEXT NOT NULL DEFAULT (datetime('now')),
    updated_at TEXT NOT NULL DEFAULT (datetime('now')),
    language_standards TEXT NOT NULL DEFAULT '["sv"]',
    config_id TEXT,
    FOREIGN KEY (config_id) REFERENCES build_configs(id)
);

CREATE TABLE source_files (
    id TEXT PRIMARY KEY,
    project_id TEXT NOT NULL,
    relative_path TEXT NOT NULL,
    absolute_path TEXT NOT NULL UNIQUE,
    language TEXT NOT NULL CHECK (language IN ('verilog', 'systemverilog', 'mixed')),
    content_hash TEXT NOT NULL,
    last_modified TEXT NOT NULL,
    size_bytes INTEGER NOT NULL,
    FOREIGN KEY (project_id) REFERENCES eda_projects(id) ON DELETE CASCADE
);

CREATE INDEX idx_source_files_project_hash ON source_files(project_id, content_hash);
CREATE INDEX idx_source_files_abs_path ON source_files(absolute_path);

CREATE TABLE modules (
    id TEXT PRIMARY KEY,
    project_id TEXT NOT NULL,
    name TEXT NOT NULL,
    source_file_id TEXT,
    def_line INTEGER NOT NULL DEFAULT 1,
    is_top BOOLEAN NOT NULL DEFAULT 0,
    parameter_count INTEGER NOT NULL DEFAULT 0,
    port_count INTEGER NOT NULL DEFAULT 0,
    instance_count INTEGER NOT NULL DEFAULT 0,
    ir_fingerprint TEXT,
    FOREIGN KEY (project_id) REFERENCES eda_projects(id) ON DELETE CASCADE,
    FOREIGN KEY (source_file_id) REFERENCES source_files(id),
    UNIQUE(project_id, name)
);

CREATE TABLE ports (
    id TEXT PRIMARY KEY,
    module_id TEXT NOT NULL,
    name TEXT NOT NULL,
    direction TEXT NOT NULL CHECK (direction IN ('input', 'output', 'inout')),
    width_min INTEGER NOT NULL,
    width_max INTEGER NOT NULL,
    is_signed BOOLEAN NOT NULL DEFAULT 0,
    default_binding TEXT,
    FOREIGN KEY (module_id) REFERENCES modules(id) ON DELETE CASCADE
);

CREATE TABLE parameters (
    id TEXT PRIMARY KEY,
    module_id TEXT NOT NULL,
    name TEXT NOT NULL,
    default_value TEXT NOT NULL,
    type_string TEXT NOT NULL,
    is_localparam BOOLEAN NOT NULL DEFAULT 0,
    FOREIGN KEY (module_id) REFERENCES modules(id) ON DELETE CASCADE
);

CREATE TABLE signals (
    id TEXT PRIMARY KEY,
    module_id TEXT NOT NULL,
    name TEXT NOT NULL,
    kind TEXT NOT NULL CHECK (kind IN ('wire', 'reg', 'logic', 'net')),
    width_min INTEGER NOT NULL,
    width_max INTEGER NOT NULL,
    has_multiple_drivers BOOLEAN NOT NULL DEFAULT 0,
    hierarchical_name TEXT NOT NULL,
    FOREIGN KEY (module_id) REFERENCES modules(id) ON DELETE CASCADE
);

CREATE INDEX idx_signals_module_hier ON signals(module_id, hierarchical_name);

CREATE TABLE instances (
    id TEXT PRIMARY KEY,
    parent_module_id TEXT NOT NULL,
    module_ref_id TEXT NOT NULL,
    instance_name TEXT NOT NULL,
    source_location_id TEXT,
    FOREIGN KEY (parent_module_id) REFERENCES modules(id) ON DELETE CASCADE,
    FOREIGN KEY (module_ref_id) REFERENCES modules(id),
    FOREIGN KEY (source_location_id) REFERENCES source_locations(id),
    UNIQUE(parent_module_id, instance_name)
);

CREATE TABLE port_bindings (
    id TEXT PRIMARY KEY,
    instance_id TEXT NOT NULL,
    port_id TEXT NOT NULL,
    signal_id TEXT NOT NULL,
    binding_expression TEXT NOT NULL,
    FOREIGN KEY (instance_id) REFERENCES instances(id) ON DELETE CASCADE,
    FOREIGN KEY (port_id) REFERENCES ports(id),
    FOREIGN KEY (signal_id) REFERENCES signals(id),
    UNIQUE(instance_id, port_id)
);

CREATE TABLE design_hierarchy (
    id TEXT PRIMARY KEY,
    module_id TEXT NOT NULL UNIQUE,
    parent_id TEXT,
    depth INTEGER NOT NULL DEFAULT 0,
    instance_id TEXT,
    FOREIGN KEY (module_id) REFERENCES modules(id) ON DELETE CASCADE,
    FOREIGN KEY (parent_id) REFERENCES design_hierarchy(id) ON DELETE CASCADE,
    FOREIGN KEY (instance_id) REFERENCES instances(id)
);

CREATE TABLE compile_units (
    id TEXT PRIMARY KEY,
    input_hash TEXT NOT NULL UNIQUE,
    object_file_path TEXT NOT NULL,
    shared_library_path TEXT,
    ir_serialization BLOB,
    compiler_version TEXT NOT NULL,
    compile_options_hash TEXT NOT NULL,
    status TEXT NOT NULL DEFAULT 'pending' CHECK (status IN ('pending', 'compiling', 'completed', 'failed', 'cached')),
    created_at TEXT NOT NULL DEFAULT (datetime('now')),
    elapsed_ms INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX idx_compile_units_input_hash ON compile_units(input_hash);
CREATE INDEX idx_compile_units_status_created ON compile_units(status, created_at);

CREATE TABLE build_configs (
    id TEXT PRIMARY KEY,
    project_id TEXT NOT NULL,
    name TEXT NOT NULL,
    opt_level INTEGER NOT NULL DEFAULT 0 CHECK (opt_level BETWEEN 0 AND 3),
    mode TEXT NOT NULL CHECK (mode IN ('quick', 'performance')),
    max_parallelism INTEGER NOT NULL DEFAULT 4 CHECK (max_parallelism > 0),
    enable_debug BOOLEAN NOT NULL DEFAULT 0,
    cache_enabled BOOLEAN NOT NULL DEFAULT 1,
    compat_mode TEXT,
    FOREIGN KEY (project_id) REFERENCES eda_projects(id) ON DELETE CASCADE
);

CREATE TABLE simulation_configs (
    id TEXT PRIMARY KEY,
    project_id TEXT NOT NULL,
    name TEXT NOT NULL,
    top_module_id TEXT NOT NULL,
    testbench_source_ids TEXT NOT NULL DEFAULT '[]',
    duration_ns INTEGER NOT NULL DEFAULT 0,
    waveform_output_path TEXT,
    coverage_enabled BOOLEAN NOT NULL DEFAULT 0,
    wall_timeout_s REAL NOT NULL DEFAULT 60.0,
    sim_args TEXT,
    FOREIGN KEY (project_id) REFERENCES eda_projects(id) ON DELETE CASCADE,
    FOREIGN KEY (top_module_id) REFERENCES modules(id)
);

CREATE TABLE build_sessions (
    id TEXT PRIMARY KEY,
    project_id TEXT NOT NULL,
    build_config_id TEXT NOT NULL,
    trigger TEXT NOT NULL CHECK (trigger IN ('manual', 'ci', 'watch')),
    status TEXT NOT NULL DEFAULT 'running' CHECK (status IN ('running', 'success', 'failed', 'timeout')),
    started_at TEXT NOT NULL DEFAULT (datetime('now')),
    finished_at TEXT,
    total_elapsed_ms INTEGER,
    cache_hits INTEGER NOT NULL DEFAULT 0,
    cache_misses INTEGER NOT NULL DEFAULT 0,
    triggering_user TEXT,
    FOREIGN KEY (project_id) REFERENCES eda_projects(id) ON DELETE CASCADE,
    FOREIGN KEY (build_config_id) REFERENCES build_configs(id)
);

CREATE TABLE engine_jobs (
    id TEXT PRIMARY KEY,
    session_id TEXT NOT NULL,
    compile_unit_id TEXT,
    action TEXT NOT NULL CHECK (action IN ('parse', 'elaborate', 'compile', 'link')),
    input_hashes TEXT NOT NULL DEFAULT '[]',
    dependency_job_ids TEXT NOT NULL DEFAULT '[]',
    status TEXT NOT NULL DEFAULT 'pending' CHECK (status IN ('pending', 'queued', 'running', 'done', 'failed')),
    enqueue_time_ms REAL NOT NULL DEFAULT 0,
    run_time_ms REAL NOT NULL DEFAULT 0,
    error_message TEXT,
    FOREIGN KEY (session_id) REFERENCES build_sessions(id) ON DELETE CASCADE,
    FOREIGN KEY (compile_unit_id) REFERENCES compile_units(id)
);

CREATE TABLE source_locations (
    id TEXT PRIMARY KEY,
    file_id TEXT NOT NULL,
    line INTEGER NOT NULL,
    column INTEGER NOT NULL,
    end_line INTEGER,
    end_column INTEGER,
    FOREIGN KEY (file_id) REFERENCES source_files(id) ON DELETE CASCADE
);

CREATE TABLE diagnostics (
    id TEXT PRIMARY KEY,
    severity TEXT NOT NULL CHECK (severity IN ('error', 'warning', 'info')),
    code TEXT NOT NULL,
    message TEXT NOT NULL,
    source_file_id TEXT,
    line INTEGER,
    column INTEGER,
    related_job_id TEXT,
    related_session_id TEXT,
    created_at TEXT NOT NULL DEFAULT (datetime('now')),
    FOREIGN KEY (source_file_id) REFERENCES source_files(id),
    FOREIGN KEY (related_job_id) REFERENCES engine_jobs(id),
    FOREIGN KEY (related_session_id) REFERENCES build_sessions(id)
);

CREATE INDEX idx_diagnostics_severity_created ON diagnostics(severity, created_at DESC);
CREATE INDEX idx_diagnostics_session ON diagnostics(related_session_id);

CREATE TABLE simulation_runs (
    id TEXT PRIMARY KEY,
    project_id TEXT NOT NULL,
    simulation_config_id TEXT NOT NULL,
    compile_unit_id TEXT NOT NULL,
    status TEXT NOT NULL CHECK (status IN ('running', 'pass', 'fail', 'error', 'timeout', 'infinite_loop')),
    start_time_ns INTEGER NOT NULL,
    final_time_ns INTEGER NOT NULL,
    total_events INTEGER NOT NULL DEFAULT 0,
    delta_cycles INTEGER NOT NULL DEFAULT 0,
    wall_clock_ms INTEGER NOT NULL DEFAULT 0,
    vcd_path TEXT,
    stdout_capture TEXT,
    stderr_capture TEXT,
    FOREIGN KEY (project_id) REFERENCES eda_projects(id) ON DELETE CASCADE,
    FOREIGN KEY (simulation_config_id) REFERENCES simulation_configs(id),
    FOREIGN KEY (compile_unit_id) REFERENCES compile_units(id)
);

CREATE TABLE waveform_events (
    id TEXT PRIMARY KEY,
    simulation_run_id TEXT NOT NULL,
    timestamp_ns INTEGER NOT NULL,
    signal_hierarchical_name TEXT NOT NULL,
    value TEXT NOT NULL,
    source_loc_file TEXT,
    source_loc_line INTEGER,
    FOREIGN KEY (simulation_run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE
);

CREATE INDEX idx_waveform_events_run_time ON waveform_events(simulation_run_id, timestamp_ns);
CREATE INDEX idx_waveform_events_signal ON waveform_events(signal_hierarchical_name);

CREATE TABLE test_runs (
    id TEXT PRIMARY KEY,
    simulation_run_id TEXT NOT NULL,
    test_name TEXT NOT NULL,
    test_file TEXT NOT NULL,
    passed BOOLEAN NOT NULL,
    duration_s REAL NOT NULL,
    assertions_triggered INTEGER NOT NULL DEFAULT 0,
    assertions_failed INTEGER NOT NULL DEFAULT 0,
    cocotb_result_xml TEXT,
    created_at TEXT NOT NULL DEFAULT (datetime('now')),
    FOREIGN KEY (simulation_run_id) REFERENCES simulation_runs(id) ON DELETE CASCADE
);
```

---

## 4. PostgreSQL Migration Hooks

For future cloud-hosted deployments, each table includes a PostgreSQL-compatible variant:

| SQLite Type | PostgreSQL Equivalent |
|------------|----------------------|
| `TEXT` (PK UUID) | `UUID PRIMARY KEY` |
| `TEXT` (foreign key) | `UUID REFERENCES ...` |
| `INTEGER` | `INTEGER` or `BIGINT` as needed |
| `REAL` | `DOUBLE PRECISION` |
| `BOOLEAN` | `BOOLEAN` |
| `BLOB` | `BYTEA` |
| `datetime('now')` | `CURRENT_TIMESTAMP` |
| `CHECK (...)` | `CHECK (...)` (same syntax) |

**Migration trigger points:**
- After MVP stabilization (Q3+), evaluate need for multi-tenant isolation
- When concurrent CI builds exceed single-process capacity
- Before adding user authentication and access control layers

No migration DDL provided yet — deferred to infrastructure spike.

---

## 5. Design Decisions

| Decision | Rationale | Alternative Considered |
|----------|-----------|----------------------|
| UUID v4 for all PKs | Collision-resistant, safe for distributed builds, no auto-increment contention | Integer auto-increment (rejected: not distributed-safe) |
| Content-hash keyed compile_units | Enables deterministic cache lookup without metadata matching | Filename+mtime approach (rejected: fragile to renames) |
| Hierarchical signal names stored as strings | Simplicity; avoids recursive CTE queries for every simulation event | Tree structure with FK self-reference (rejected: complex writes) |
| Separate waveform_events table (not materialized in MVP) | Allows eventual full signal tracing without VCD parse overhead | VCD-only (current): no DB storage, file-based only |
| SQLite-first, PostgreSQL hook-ready | Zero-deployment-cost MVP; migration path documented | PostgreSQL from day one (rejected: adds operational burden) |

---

## 6. Entity Count Summary

| Entity | Row Count Estimate (Typical Design) | Notes |
|--------|-------------------------------------|-------|
| EDA_PROJECT | 1 | Per-project-root |
| SOURCE_FILE | 10–10,000 | Scales with design size |
| MODULE | 5–5,000 | One per module definition |
| PORT | 50–50,000 | ~5 ports/module average |
| PARAMETER | 0–10,000 | Optional feature |
| SIGNAL | 100–100,000 | Net + reg declarations |
| INSTANCE | 50–50,000 | Instantiated modules |
| PORT_BINDING | 50–50,000 | One per port per instance |
| DESIGN_HIERARCHY | 5–5,000 | Equal to module count |
| COMPILE_UNIT | 1–100 | Per unique input combination |
| BUILD_SESSION | 1–1,000/day | Per CI/build invocation |
| ENGINE_JOB | 10–1,000/session | Depends on parallelism |
| DIAGNOSTIC | 0–10,000 | Errors/warnings produced |
| SIMULATION_RUN | 1–100/day | Per sim invocation |
| WAVEFORM_EVENT | 0–1,000,000+ | Logged summary only in MVP |
| TEST_RUN | 0–1,000/day | Per test executed |

---

*Status: PROPOSED — Data model locked for MVP schema. Future extensions require Architect review per ECC process.*
