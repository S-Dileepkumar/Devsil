# RTL Development Workflow Pain Points

> **Document purpose:** Document the frustrations and inefficiencies experienced by RTL developers with current toolchains, to inform DevSil's value proposition.
> **Status:** Finding (synthesized from public discussion, papers, and community feedback)
> **Related:** `product-definition.md` Section 1 (Problem Statement)

---

## 1. Compilation Speed

### 1.1 Slow Full Compiles (Finding)

**Symptom:** Engineers report full RTL compiles taking minutes to hours depending on design size.

**Root causes identified:**
- Monolithic translation units (single large compiled file)
- No incremental build support (full recompile on every change)
- Poor parallelism utilization
- Redundant analysis across modules

**Developer quote (paraphrased from public forums):** *"Every time I change one line in my top-level testbench, I wait 3 minutes for the whole design to recompile even though nothing else changed."*

**DevSil mitigation:** Content-addressed cache + dependency graph + parallel compilation of independent units. Target: <10% rebuild time for single-file changes.

---

## 2. Error Diagnostics

### 2.1 Opaque Error Messages (Finding)

**Symptom:** Error messages point to generated/intermediate files rather than source, or lack sufficient context.

**Examples:**
- Port mismatch errors with line numbers pointing to auto-generated wrapper code
- Type errors without showing the actual types involved
- Missing module errors without listing search paths
- Cascade failures where one error generates ten follow-on errors

**Impact:** Developers spend 20-40% of debugging time deciphering tool output rather than fixing design issues.

**DevSil mitigation:** Source-preserving diagnostics, diagnostic aggregation (find all errors in one pass), clear type display.

---

## 3. Tool Fragmentation

### 3.1 Manual Glue Between Tools (Finding)

**Symptom:** RTL workflows require manually stitching together parsing, compilation, simulation, waveform viewing, and coverage collection.

**Typical fragmentation:**
1. Parser/lint: Verilator or custom script
2. Simulation: ModelSim/VCS/cocotb (separate invocation)
3. Waveform viewer: GTKWave or commercial tool (manual file transfer)
4. Coverage: Separate tool or manual scripting
5. Regression: Custom Makefile or Jenkins pipeline

**Impact:** Context switching, manual error-prone steps, inconsistent state management.

**DevSil mitigation:** Unified CLI orchestrator manages the entire flow from source to waveform with a single command.

---

## 4. Incremental Build Absence

### 4.1 No True Incremental Support (Fact)

**Symptom:** Most open-source simulators do not track cross-module dependencies. Changing one module recompiles everything.

**Technical root cause:**
- Traditional simulators generate a single monolithic C++ file
- No persistent dependency database between sessions
- Cache keys often miss relevant inputs (flags, parameters, headers)

**DevSil mitigation:** Content-addressed cache keyed on (source contents + options + dependency hashes). Cache invalidation triggered by any input change.

---

## 5. Debug Experience

### 5.1 Waveform Debugging Gaps (Finding)

**Symptom:** Current debug workflows require multiple tool invocations and manual file management.

**Pain points:**
- Waveform files (VCD/FST) can be gigabytes for large simulations
- No source-to-waveform correlation in basic tools
- Hard to navigate hierarchies in large designs
- Limited signal filtering/search capabilities in open tools

**DevSil mitigation:** Integrated VCD writer with hierarchical navigation hints. Planned: FST support for compressed waveforms in Q3.

---

## 6. Licensing Lock-In

### 6.1 Proprietary Tool Dependencies (Fact)

**Symptom:** Academic and small-team projects are locked into expensive commercial licenses or forced to use older/free-tier commercial versions with limitations.

**Impact:** Limits accessibility, creates vendor dependency, prevents custom extensions.

**DevSil mitigation:** Fully open-source core with optional cloud-hosted premium features. No license server dependency.

---

## 7. CI/CD Integration Challenges

### 7.1 Poor Pipeline Friendliness (Finding)

**Symptom:** Many EDA tools are designed for interactive desktop use, not headless CI execution.

**Issues:**
- GUI-dependent tools requiring X11 forwarding or virtual displays
- Non-deterministic behavior (timestamps in outputs, random seed issues)
- No structured JSON output for machine parsing
- Long startup times (>30s) for tool initialization

**DevSil mitigation:** CLI-first design, deterministic output, JSON logging, fast startup (<3s target).

---

## 8. Summary: Priority Ranking of Pain Points

| Rank | Pain Point | Severity | DevSil Impact |
|------|-----------|----------|---------------|
| 1 | Slow compiles / no incremental builds | Critical | **Primary differentiator** |
| 2 | Opaque error diagnostics | High | Strong UX improvement |
| 3 | Tool fragmentation | High | Core value proposition |
| 4 | Debug/waveform friction | Medium | Differentiator vs. bare Verilator |
| 5 | CI/CD unfriendliness | Medium | Enables cloud deployment |
| 6 | Licensing lock-in | Medium | Opens academic/small-team market |

---

*Tagged: Finding (community-sourced pain points)*
*Note: Severity ratings reflect assumed impact; will be validated with user research in Milestone 3*
