# DevSil Execution Model

> **Document purpose:** Define the delta-cycle accurate simulation semantics, scheduling algorithm, and concurrency model for the event-driven runtime engine.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `system_architecture.md` §3.5, `research/technical_feasibility.md` §2.4

---

## 1. Scheduling Regions (IEEE 1800 compliant subset)

The simulator implements four scheduling regions in strict order per simulation time step:

| Region | Execution Order | Description | MVP Support |
|--------|----------------|-------------|-------------|
| Active | 1st | Immediate assignments (`assign`, continuous) | ✅ Yes |
| Event | 2nd | Sensitivity-list activations triggered by active-region changes | ✅ Yes |
| NBA (Non-Blocking Assignment) | 3rd | Delayed updates to registers (`<=` operator) | ✅ Yes |
| Restart | 4th | Re-evaluate processes whose sensitivity lists changed in NBA | ⚠️ Partial — minimal restart needed for correct behavior |

Within each region, statements are processed in declaration order (top-to-bottom within a module, outer-to-inner for hierarchical instances).

---

## 2. Delta-Cycle Mechanics

A delta cycle is an infinitesimal time step with no wall-clock advance. Multiple delta cycles occur when feedback loops exist between combinational blocks.

### Delta Cycle Termination Conditions
1. No further events scheduled in the current simulation time
2. Maximum delta cycle count (1,000,000) exceeded — simulation halts with `INFINITE_LOOP` error
3. Simulation duration reached (`$finish` called or `--duration` timer fired)

### Delta Cycle Counter
Each simulation time step maintains an internal `delta_count: u32`. Incremented atomically at region boundary. Reset to zero when simulation time advances.

```
if delta_count >= MAX_DELTA_CYCLES:
    raise SimulationException("Infinite delta-loop detected")
```

---

## 3. Event Queue Data Structure

The core event queue is a **min-heap ordered by (simulation_time, region_priority, insertion_order)**.

```
Event {
    timestamp_ns: u64,        // absolute simulation time
    region: RegionOrdinal,    // 0=Active, 1=Event, 2=NBA, 3=Restart
    sequence: u32,            // insertion order for stable sort
    handler: Box<dyn FnOnce()>, // closure executing the scheduled action
    source_loc: SourceLocation, // for diagnostic reporting
}
```

### Push/Pop Semantics
- **Push:** O(log n) heap insert
- **Pop:** O(log n) heap extract-min; if tie on `(timestamp_ns, region)`, lower `sequence` wins (FIFO stability)
- **Peek:** O(1) — check next event without removal (used for delta-count monitoring)

---

## 4. Procedural Block Execution Model

### 4.1 `always_comb`
Executed in the **Event** region whenever any signal in its sensitivity list changes value.
- No delay specified
- Evaluated synchronously within the region
- Can drive Active-region signals (immediate effect on next pop)

### 4.2 `always_ff @(posedge clk)`
Executed in the **NBA** region when `clk` transitions low→high.
- Clock edge detection uses edge-sensitive event scheduling
- Only fires on rising edge (MVP: no `negedge` or `edge(clk)` support)
- Scheduled delta-cycle offset: 0 (same time step, NBA region)

### 4.3 `initial`
Executed once at simulation time 0, in the **Active** region.
- Processes terminate automatically after their statement list completes
- Cannot be re-triggered

### 4.4 `always @(event_expr)`
General event-controlled procedural block.
- `event_expr` supports: signal name, `posedge signal`, `negedge signal`
- Scheduled in the **Event** region on the triggering transition

---

## 5. Signal Assignment Semantics

### 5.1 Continuous Assignments (`assign`)
Always evaluated in the **Active** region. Changes take effect immediately upon evaluation. Multiple drivers on the same net resolve via last-written-wins (MVP simplification; tri-state resolution deferred to Q3).

### 5.2 Blocking Assignments (`=`)
Evaluated in the current region immediately. Value visible to subsequent expressions in the same procedural block.

### 5.3 Non-Blocking Assignments (`<=`)
Scheduled for the **NBA** region. Current value captured at scheduling time; update applied when NBA region executes.

### 5.4 Delayed Assignments (`=#` or `=>`)
Not supported in MVP. If encountered, diagnostic emitted: `UNSUPPORTED_DELAY_ASSIGNMENT`.

---

## 6. Concurrency Model

### MVP: Single-Threaded
All scheduling, event processing, and signal updates occur on the main simulator thread. No lock contention; deterministic execution order guaranteed.

### Post-MVP Expansion Path
- Multi-threaded event queue protected by `RwLock<VecDeque<Event>>` for read-heavy regions
- Delta-cycle scheduler forked into worker threads per region
- Race condition tests added before enabling threading

**Concurrent scheduling is NOT attempted in MVP.** The single-threaded model provides the baseline for correctness validation; any multi-threading must reproduce its observable behavior exactly.

---

## 7. Simulation Time Model

Time is represented as `u64` nanoseconds from simulation epoch. Wall-clock conversion handled transparently.

| Operation | Resolution | Overflow Handling |
|-----------|-----------|-------------------|
| Timestamp increment | ±1 ns | Saturate at `u64::MAX`; emit overflow diagnostic |
| Precision loss | None — integer arithmetic | Exact for all practical SV simulations |
| `$display("%t", $time)` | Prints as signed decimal ns | Format as positive unsigned |

---

## 8. Stimulus Injection

Stimulus sources accepted by MVP:

1. **Inline testbench** — SV `initial` block or Python harness providing signal drives
2. **VCD input** — replay from existing VCD file (use case: golden-reference comparison)
3. **ASCII vector file** — line-oriented `time value` pairs (future Q3)

Stimulus signals are injected into the event queue at their specified timestamps. Conflicting simultaneous stimuli resolved by injection order (first-stated-wins).

---

## 9. Coverage Collection Stubs

MVP includes bare-collection infrastructure without assertion analysis:

| Coverage Element | MVP Support | Granularity |
|-----------------|-------------|-------------|
| Line coverage | Stub only | File-level boolean (covered/not covered) |
| Toggle coverage | Not implemented | — |
| FSM coverage | Not implemented | — |
| Condition coverage | Not implemented | — |

Coverage data collected but not validated; `devsil report --coverage` prints placeholder percentages. Full coverage integration gated behind Q3 spike.

---

## 10. Timeout & Resource Guardrails

| Guardrail | Limit | Behavior |
|-----------|-------|----------|
| Max delta cycles per time step | 1,000,000 | Halt simulation, emit `INFINITE_LOOP` error |
| Max wall-clock time per sim | Configurable (default 60s) | Kill process, return `TIMEOUT` status |
| Max memory per sim run | Configurable (default 4 GiB) | OOM guard triggers graceful shutdown with partial results |
| Max VCD file size | Configurable (default 500 MB) | Truncate output, emit `WAVEFORM_TRUNCATED` warning |

---

*Status: PROPOSED — Scheduling semantics locked for MVP. Extensions require Architect review per ECC process.*

---

## T-007 Ambiguity Resolutions (2026-11-30)

Architect decisions resolving the five ambiguities flagged in `logs/execution_trace.log`
(pre-T-007 readiness audit). These are normative for the NativeSimEngine delta-cycle
scheduler (T-007 Phase 3) and bind the sim-engineer implementation. Supersedes any
inference from §1–§2 where they conflict. No IR (`src/core/ir.h`) field changes — GATE 3
not triggered. Cross-ref: ADR-003 (engine selection), ADR-008 (Verilator compat mode:
native path semantics are authoritative for the dual-engine VCD parity test).

### R1. NBA capture/apply timing
An NBA update is **captured exactly once, at the moment the `<=` statement executes** in
the region currently running (Active or Event), and **applied atomically as a batch when
the NBA region of that delta cycle begins**. While the batch applies, no statement may
read a pending NBA value — reads always see the pre-NBA value. After the batch completes,
observers fire, which may schedule new Active/Event events for the *next* delta cycle.

```cpp
// NOTE: NBA two-phase — capture at scheduling time, apply at region start.
// Reads between capture and apply return the OLD value. Never apply per-item.
NbaUpdate { ValueT captured; /* frozen at <= execution */ };
```

### R2. Intra-cycle event pull
Region execution is a **fixed four-pass pipeline per delta cycle** (Active → Event → NBA
→ Restart); a pass does not re-enter itself. An event enqueued during region R is
scheduled with region ordinal ≥ R's target: if the target region is **later in the same
delta cycle's pass order**, it executes in that same delta cycle; if the target region is
**the same or earlier**, it executes in the **next delta cycle**. Concretely: an Active
statement enqueuing another Active event → next delta cycle. This makes delta cycles
bounded, deterministic, and matches §2's feedback-loop model.

```cpp
// NOTE: next_region = (target_ordinal >= current_ordinal) ? target : next_delta_cycle;
// Same-region or earlier-region events always defer one delta cycle.
```

### R3. MAX_DELTA_CYCLES scope
**1,000,000 is a per-simulation-time-step limit, not a whole-run limit** — the counter
resets to zero every time simulation time advances (§2 "Reset to zero when simulation
time advances"). A run of N time steps may legally perform up to N × 10⁶ delta cycles.
§10's "Max delta cycles per time step" wording is confirmed as the intent.

### R4. INFINITE_LOOP guard timing
The guard fires **at the top of the delta-cycle loop, before any region pass is
dispatched**: `delta_count` is checked (not yet incremented) against
`MAX_DELTA_CYCLES`; on breach, the time step aborts with `INFINITE_LOOP` and zero
region passes of the would-be cycle execute. This guarantees exactly 1,000,000 region
passes per time step maximum, and that the error is emitted before, not after, any
work in the triggering delta cycle.

```cpp
// NOTE: Guard is pre-emptive at delta-cycle entry — never after work starts.
while (queue.has_events(t)) {
    if (delta_count >= MAX_DELTA_CYCLES)
        return SimError::INFINITE_LOOP;   // fires here, before any region pass
    ++delta_count;
    run_region_pass(t);
}
```

### R5. Restart trigger conditions
Restart re-evaluates **only processes whose sensitivity lists contain a signal whose
value changed by the NBA batch applied in this delta cycle**. Implementation: after the
NBA apply, walk the set of signals written by the batch; for each, consult the observer
map; any `always_ff` / `always` process triggered by one of those signals is re-scheduled
in the Restart region **of the same delta cycle**. Restart statements may only enqueue
events into Active/Event regions (i.e., deferred to the next delta cycle per R2); they
cannot schedule further NBA updates in the same delta cycle. No other restart triggers
exist in the MVP (no `fork`/dynamic sensitivity editing) — "partial — minimal restart"
from §1 is hereby precisely defined as above.

*These five resolutions unblock T-007 Phase 3. Any deviation requires a new ADR and
re-confirmation of ADR-008's dual-engine parity test plan.*
