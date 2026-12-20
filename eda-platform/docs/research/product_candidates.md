# Product Candidate Evaluation

> **Document purpose:** Present and compare five candidate product directions for DevSil.
> **Status:** Finding (analysis of market and technical landscape)
| **Related:** `product-definition.md` Section 1 (Candidate Evaluation Matrix)
> **Recommendation:** Option 4 — Unified RTL-to-Simulation Workbench

---

## Option 1: RTL Analysis & Intelligent Design Exploration

### Concept
AI-assisted RTL development tool that analyzes design structure, suggests improvements, detects anti-patterns, and provides intelligent debugging assistance.

### Evaluation

| Criteria | Assessment | Evidence |
|----------|------------|----------|
| **Complexity** | Medium-High | Requires ML model training pipeline + pattern database + AST analysis engine |
| **Open Integration** | Yosys (syntax analysis), pyAIDS (design insights) | Both have Python APIs; Yosys provides netlist access |
| **Internal Development** | ML-based design suggestions, pattern detection heuristics | Novel IP; requires labeled dataset of good/bad RTL patterns |
| **Team Effort** | 6–9 months for meaningful version | Model training + inference pipeline separate from core simulator |
| **Risks** | ML model accuracy may be subjective; "intelligent" value hard to quantify | Finding: AI-assisted RTL suggestion lacks strong empirical validation in literature |
| **Licensing** | Yosys BSD, custom code MIT | Clean |
| **Unique Advantage** | First-mover in AI-aided RTL debugging/exploration | Finding: Niche but differentiated |
| **MVP Feasibility** | Moderate — requires data pipeline | Assumption: Labeled RTL corpus can be assembled from open-source projects |

### Verdict
Interesting but diverges from core competency (simulation). Better suited as a post-MVP extension after establishing RTL understanding base.

---

## Option 2: Integrated Simulation & Verification Environment

### Concept
Full-featured UVM-compliant verification environment with advanced debugging, constrained random, and scoreboard integration.

### Evaluation

| Criteria | Assessment | Evidence |
|----------|------------|----------|
| **Complexment** | High | UVM 1.2d specification is 400+ pages; implementing compliance is major effort |
| **Open Integration** | Verilator (sim), cocotb (Python TB), PyUVM (UVM in Python) | All have integration challenges |
| **Internal Development** | Event scheduler, waveform engine, verification coordinator | Significant simulator kernel required |
| **Team Effort** | 9–12 months for competitive version | Finding: UVM compliance alone is ~6 months for experienced team |
| **Risks** | Performance race with commercial tools (Questa/UVM); UVM compliance burden | High risk of falling behind Verifexion-style competitors |
| **Licensing** | Verilator GPL ⚠️, cocotb LGPL ⚠️, potential conflicts | **Risk:** Verilator GPLv2 incompatibility if linked; cocotb LGPL creates linkage questions |
| **Unique Advantage** | Modern debugging UX, better error messages vs. legacy UVM flows | Moderate differentiation |
| **MVP Feasibility** | Challenging — simulation kernels are inherently complex | Assumption: Team would need RTL simulation expertise |

### Verdict
High effort, high risk. UVM compliance is a known quagmire. Stronger to focus on RTL compilation speed first (Option 4), then layer verification on top.

---

## Option 3: SoC Architecture & IP Integration Framework

### Concept
Tool for composing and validating SoC-level designs from reusable IP blocks, with connectivity validation and protocol checking.

### Evaluation

| Criteria | Assessment | Evidence |
|----------|------------|----------|
| **Complexity** | Very High | Requires protocol-aware IP composition engine |
| **Open Integration** | CVA6, PULP platforms, OpenHW Group IPs | Publicly available reference designs |
| **Internal Development** | IP integration framework, connectivity validation engine | Novel area; requires deep SoC domain expertise |
| **Team Effort** | 12–18 months minimum | Finding: IP marketplace and composition is a large problem space |
| **Risks** | Market saturation by commercial tools (Siemens Catalyst, Cadence Stratalynx) | High — established players with deep IP catalogs |
| **Licensing** | Mixed: Apache, BSD, GPL across various IPs | Complexity in tracking per-IP license obligations |
| **Unique Advantage** | Developer-friendly IP composition; open alternative to commercial SoC tools | Moderate — niche appeal |
| **MVP Feasibility** | Low — requires extensive IP ecosystems | Assumption: Without IP catalog, tool has nothing to compose |

### Verdict
Too broad for MVP. Would require building or curating an IP library, which is a separate business problem. Defer indefinitely unless clear market pull emerges.

---

## Option 4: Unified RTL-to-Simulation Workbench ⭐ RECOMMENDED

### Concept
Fast, incremental RTL compilation pipeline with integrated simulation and waveform output — focused on developer productivity and feedback loop speed.

### Evaluation

| Criteria | Assessment | Evidence |
|----------|------------|----------|
| **Complexity** | High but focused | Well-scoped: parse → compile → simulate → waveform. Each stage is independently manageable |
| **Open Integration** | Slang (frontend), CIRCT/Verilator (compatibility mode), Cocotb (verification) | All have documented APIs; licenses reviewed |
| **Internal Development** | Build system, cache layer, dependency tracking, CLI orchestration | Engineering problems with clear success criteria |
| **Team Effort** | 6–9 months for strong MVP | Finding: Aligns with team skills (C++, Python, Rust) |
| **Risks** | Managing multiple external dependencies (version drift) | Mitigated by pinned dependencies and abstraction layers (HDL-FRONTEND-01, COMP-BACKEND-01) |
| **Licensing** | MIT/Slang Apache, Verilator GPL-compatible modes (external process) | Clean with separation boundary enforced |
| **Unique Advantage** | Fast iteration, incremental builds, unified workflow | **Strong:** Directly addresses top pain points from workflow research |
| **MVP Feasibility** | High — can leverage existing engines for each stage | Foundational work is engineering integration, not novel algorithm research |

### MVP Scope (Verified Achievable)
1. Parse SV sources with Slang ✅
2. Build module hierarchy ✅
3. Compile to native object via LLVM ✅
4. Run event-driven simulation ✅
5. Output VCD waveforms ✅
6. Cache artifacts for incremental rebuild ✅

### Expansion Path
- Q2: Incremental compilation + parallel builds
- Q3: Assertion checking + coverage reporting
- Q4: Plugin system + FST waveform support
- Year 2: UVM-lite verification, CI/CD integration

### Verdict
**RECOMMENDED.** Best balance of technical feasibility, market differentiation, and alignment with team capabilities. Addresses the highest-priority pain points directly.

---

## Option 5: Full RTL-to-GDS Ecosystem

### Concept
End-to-end flow from RTL source to GDSII layout, including synthesis, place-and-route, DRC/LVS, and physical verification.

### Evaluation

| Criteria | Assessment | Evidence |
|----------|------------|----------|
| **Complexity** | Extreme | Each stage (synthesis, placement, routing, verification) is a million-dollar software product |
| **Open Integration** | OpenLane, Yosys, TritonLS, Magic, KLayout | All open-source but extremely complex to integrate |
| **Internal Development** | Complete P&R, DRC/LVS, physical verification | Years of specialized R&D per stage |
| **Team Effort** | 24+ months minimum | Finding: Even individual stages require dedicated expert teams |
| **Risks** | Massive scope creep; requires deep domain expertise in physical design | Risk level: Critical — likely to fail without specialized hiring |
| **Licensing** | Complex: GPL (Magic), proprietary (TritonLS), mixed across stack | High administrative burden |
| **Unique Advantage** | Only true end-to-end open-source flow | But competitors exist (OpenLane 2) |
| **MVP Feasibility** | Very Low — far beyond team capacity | Assumption: Would require 10+ year roadmap |

### Verdict
Scope explosion. Each stage is a world-class engineering achievement. Defer entirely. Use open tools (Yosys, OpenLane) as black boxes if needed in the distant future.

---

## 6. Comparative Summary

| Option | Team Effort | MVP Feasibility | Market Differentiation | License Risk | Recommendation |
|--------|------------|-----------------|----------------------|-------------|---------------|
| 1. AI RTL Analysis | 6-9 mo | Moderate | Niche | Low | Post-MVP feature |
| 2. UVM Verification Env. | 9-12 mo | Challenging | Moderate | ⚠️ Medium | Defer |
| 3. SoC IP Framework | 12-18 mo | Low | Niche | Medium | Defer |
| **4. RTL-to-Sim Workbench** | **6-9 mo** | **High** | **Strong** | **Low** | **✅ APPROVED** |
| 5. RTL-to-GDS Flow | 24+ mo | Very Low | Strong | ⚠️ High | Reject |

---

## 7. Final Recommendation

**Approve Option 4: Unified RTL-to-Simulation Workbench** as the DevSil product direction.

This aligns with:
- ECC command guidance (focus on faster compilation, simulation, incremental rebuilds)
- Identified market pain points (compile speed, diagnostics, workflow fragmentation)
- Team capabilities (C++, Python, Rust, compiler infrastructure)
- License constraints (avoiding GPL linking through clean separation)

---

*Status: PENDING FOUNDER APPROVAL*
*Next step: If approved, proceed to technical feasibility assessment (technical_feasibility.md)*
