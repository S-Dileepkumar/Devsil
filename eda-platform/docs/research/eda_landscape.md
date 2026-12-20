# EDA Market Landscape — Commercial & Open-Source Tool Survey

> **Document purpose:** Catalog the commercial and open-source EDA tool landscape to inform DevSil's positioning and integration strategy.
> **Status:** Finding (industry knowledge, documented for reference)
> **Related:** `product-definition.md` Section 1 (Market Context), `open_source_engine_matrix.md`

---

## 1. Commercial EDA Tool Market

### 1.1 Major Vendors and Pricing

| Vendor | Key Products | Typical License Cost | Target Segment |
|--------|-------------|---------------------|----------------|
| Synopsys | Design Compiler, Primetime, VCS, Verilog Compiler Simulator | $50K–$500K/year per seat | Large fabless, foundries |
| Cadence | Innovus, Spectre, Virtuoso, Xcelium | $40K–$400K/year per seat | Large fabless, IDM |
| Siemens EDA (Mentor) | Questa, Incisive, Calibre | $30K–$350K/year per seat | All segments |
| Arm (DS-5) | DS-5, Proteus | $20K–$200K/year | MCU/SoC designers |
| Ansys | RedHawk, Icepak | $50K+/year | Physical design, signoff |

**Finding:** Commercial license costs are the dominant barrier for academic programs and small teams (<50 engineers).

### 1.2 Market Segmentation

| Segment | Size | Tool Needs | Willingness to Pay |
|---------|------|------------|-------------------|
| Top-20 Fabless (Apple, NVIDIA, Qualcomm) | ~20 companies | Full signoff flow | $1M+/year |
| Mid-size Fabless (10-50 engineers) | ~200 companies | Critical path tools only | $100K–$500K/year |
| Academic/Research Labs | ~5000 worldwide | Educational licenses or OSS | <$5K/year |
| Hardware Startups | Growing (~500 active) | Lean, cloud-friendly tools | $10K–$50K/year |
| Open-Source Hardware (OpenHW, RISC-V Intl) | Niche but influential | Full OSS stack preferred | $0 (sponsorship model) |

### 1.3 Growth Trends (Fact)

- Global EDA market: ~$18B (2024), growing at ~7% CAGR
- Open-source hardware movement driving demand for OSS toolchains
- Cloud-native EDA adoption accelerating post-2023
- AI/ML-assisted design gaining traction in synthesis and verification

---

## 2. Open-Source EDA Tools Catalog

### 2.1 RTL Compilers & Parsers

| Tool | Language Support | License | Maturity | Notes |
|------|-----------------|---------|----------|-------|
| **Slang** | SystemVerilog | Apache 2.0 | High (active) | Fastest SV parser; modern C++ API; recommended for DevSil frontend |
| Yosys | Verilog/SV | BSD | High | Synthesis-focused; not a simulator; good for analysis |
| Verilator | Verilog/SV subset | GPL v2 | High | Industry-standard open simulation; GPLv2 linkage risk for DevSil |
| Icarus Verilog | Verilog only | GPL v3 | Medium | Limited SV support; outdated feature set |
| ghdl | VHDL | GPL + runtime exception | Medium | VHDL-focused; irrelevant for SV-first DevSil |
| CIRCT / Arcilator | MLIR-based SV | Apache 2.0 | Emerging | Strong long-term potential; JIT evaluation gated to Q2 |

### 2.2 Simulation Engines

| Tool | Approach | License | Status |
|------|----------|---------|--------|
| cocotb | Python testbench + external sim | LGPL | Mature; recommended for TB framework |
| Verilator inline | C++ generation + linking | GPL ⚠️ | **LICENSE INCOMPATIBLE** for direct linking |
| ModelSim/Questa free tier | Commercial restricted | Proprietary | 30-day eval; no perpetual license |

### 2.3 Verification Frameworks

| Tool | Focus | License | Assessment |
|------|-------|---------|------------|
| PyUVM | UVM in Python | Apache 2.0 | Feature-complete UVM implementation; deferred to post-MVP |
| cocotb + pytest | Custom verification | LGPL + MIT | Recommended MVP verification approach |
| SVUnit | Unit testing for SV | Proprietary | Not relevant for OSS stack |

### 2.4 Physical Design & Layout

| Tool | Capability | License | Assessment |
|------|-----------|---------|------------|
| OpenLane 2 | Full RTL-to-GDS flow | BSD | Comprehensive but complex; external use only |
| Magic | DRC/LVS | BSD | Essential for layout; outside DevSil scope |
| KLayout | GDS viewer/editor | BSD AGPL | Viewer; acceptable as dependency |

---

## 3. Competitive Positioning Map

```
                    HIGH COST ──────────────────────────────►
                    
     Commercial    │   ████████████  Synopsys/VCS
     Full-Stack    │   ████████████  Cadence/Xcelium  
     Tools         │   ██████████░░  Siemens/Questa     
                    │   ░░░░░░░░░░░░  (none occupy low-cost high-capability)
                    │   ████████████  DevSil PROPOSED
     Open-Source   │   ░░░░░░░░░░░░  Yosys (no sim)
     Lightweight   │   ████████░░░░  Verilator (GPL risk)
     Tools         │   ██████░░░░░░  Icarus (limited)   
                    │   ░░░░░░░░░░░░  cocotb (TB only)   
                    └───────────────────────────────────────►
                    LOW CAPABILITY                           HIGH CAPABILITY
```

**Finding:** No open-source tool occupies the "low cost, full RTL-to-sim workflow" space. Verilator covers compilation+sim but lacks integration and has GPL constraints. cocotb covers verification but not compilation. This gap is DevSil's entry point.

---

## 4. Key Takeaways

1. **Market gap confirmed:** No integrated open-source RTL-to-simulation tool exists with clean licensing.
2. **Academic/small-team segment underserved:** Commercial tools are prohibitively expensive; current OSS options require manual assembly.
3. **Open-source hardware movement creating pull:** RISC-V, OpenHW Group, and Chisel ecosystem need better dev tooling.
4. **Verilator dominance creates expectation baseline:** Any competing tool must match or exceed Verilator compile speed on representative benchmarks.
5. **Licensing clarity is competitive advantage:** Clean Apache/MIT stack vs. Verilator's GPL creates differentiator for corporate adopters.

---

*Tagged: Finding (industry landscape survey)*
