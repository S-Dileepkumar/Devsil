# Mission T-050 — CLI Observability & Coverage Interoperability

- **Objective:** Plan compatible CLI modes, opt-in run statistics, transcript capture,
  standards-based coverage export, and truthful reporting of unavailable coverage.
- **Requirements (IDs):** CLI-OBS-001, CLI-MODE-001, CLI-TEE-001, VER-UCIS-001,
  QA-COVERAGE-TRUTH-001.
- **Scope:** Add the five planned deliverables T-051 through T-055 listed below. Keep all
  optional output features opt-in and preserve existing command-line behavior by default.
- **Out of scope:** New simulation semantics, new coverage instrumentation, unsupported
  covergroup/expression data collection, proprietary UCDB/WLF formats, and changes to the
  GPLv2 Verilator process boundary.
- **Architecture constraints:**
  - Preserve the current report-only behavior when a source path is supplied without an
    explicit mode. Do not reinterpret existing positional arguments or `--sim` invocations.
  - Keep statistics disabled by default; machine-readable statistics must be one
    schema-versioned JSON object on one line and must not contaminate existing stdout
    pipelines.
  - UCIS XML must be generated from coverage measurements actually stored in DevSil's
    coverage database. Do not fabricate source IDs, bins, hit counts, or unsupported metrics.
  - Continue to identify unsupported or uncollected coverage as unavailable, not zero.
  - Keep implementation clean-room and compatible with the project's Apache-2.0 license.
- **Assigned workers:** Main implementation; independent code review at implementation
  closeout.
- **Task breakdown:**
  - **T-051 — Run statistics:** Add an opt-in JSON statistics footer reporting schema
    version, wall time, CPU time, peak RSS, and simulation time when available. Omit
    unavailable platform/process measurements rather than inventing zero values.
  - **T-052 — Coverage truth contract:** Specify and test that report formats distinguish
    measured zero from not collected/unavailable; retain the current behavior that does not
    claim unsupported functional, expression, condition, function, path, or FSM coverage.
  - **T-053 — UCIS XML:** Export supported, source-backed coverage data to UCIS 1.0 XML from
    the existing SQLite database. Escape XML content, reject malformed input explicitly,
    and omit unsupported or untraceable records rather than emitting lossy placeholders.
  - **T-054 — Explicit CLI modes:** Add `--parse`, `--compile`, and `--simulate`; define and
    test stage boundaries, diagnostics, and output for each mode. Preserve report-only
    positional invocation as the compatibility default.
  - **T-055 — Transcript capture:** Add `--tee <file>` to capture CLI output while keeping
    normal console output and exit behavior intact; define how stdout/stderr are represented
    in the transcript and report write failures explicitly.
- **File ownership:** T-051: `src/main.cpp`, CLI statistics helper, and focused tests.
  T-052: `src/cli/coverage_report.{h,cc}`, coverage tests, and directly related docs.
  T-053: coverage exporter, `src/main.cpp`, and UCIS-focused tests. T-054/T-055: CLI
  implementation and CLI tests. One task owns each touched file during implementation;
  integrate overlapping `src/main.cpp` edits serially.
- **Dependencies:** T-052 depends on the existing T-011 coverage schema. T-053 depends on
  T-052's truth/availability contract and T-011's stored measurements. T-051 and T-054 are
  independent. T-055 follows T-054 if they share CLI argument-plumbing files; otherwise it
  may proceed independently after ownership is coordinated.
- **Implementation plan:** Deliver as opt-in additions. Preserve current CLI output in the
  default path. Derive statistics and coverage exports only from measured runtime/process
  data. Add explicit mode behavior without silently changing old invocations. Text, HTML, and
  JSON reports must label unsupported metrics unavailable; UCIS export must omit unsupported
  metric records and never imply they were measured as zero. Document that distinction.
- **Test plan:** Add focused tests for default-output compatibility; opt-in JSON line count,
  parseability, schema version, and optional measurements; UCIS XML escaping, schema shape,
  zero-hit versus absent metrics, malformed database handling, and measured-value round trips;
  mode precedence and legacy invocations; transcript capture, console preservation, and
  output-file failures. Run focused CTest suites and existing CLI/coverage integration tests.
- **Validation evidence:** Planning-only record. No implementation or tests have been run.
- **Independent review:** Required for implementation closeout; review format compatibility,
  legacy CLI behavior, UCIS data fidelity, and unsupported-metric handling.
- **Integration:** Update the CLI reference, coverage guide, roadmap, and task board only as
  deliverables become implemented and verified. Do not mark the mission complete based on a
  plan or schema sketch.
- **Known limitations:** The current runtime does not collect functional covergroup,
  coverpoint, cross, or bin samples and does not provide complete expression/condition/
  function/path/FSM measurements. T-053 must not represent those absent data as measured
  zeros. CPU and peak-memory APIs may not exist on every supported platform.
- **Deliverables:** T-051 through T-055 plans, focused regression coverage, compatible CLI
  behavior, UCIS XML export of eligible measurements, and user documentation.
- **Founder approval gate:** GATE 2 approval is required before implementation. Status:
  **PLANNING — awaiting gate; no implementation authorized by this planning record.**
