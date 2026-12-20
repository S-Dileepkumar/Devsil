# Licensing Risk Register

> **Document purpose:** Map all third-party software licenses used by DevSil, identify conflicts, derivative work risks, and attribution requirements.
> **Status:** Finding (license analysis)
> **Related:** `product-definition.md` Section 4 (License Constraints), `open_source_engine_matrix.md`

---

## 1. License Inventory

### 1.1 Approved Permissive Licenses (No Restrictions)

| Component | License | Version Constraint | Attribution Required |
|-----------|---------|-------------------|---------------------|
| Slang frontend | Apache 2.0 | 2.x stable | ✅ Yes — LICENSE + NOTICE files |
| LLVM backend | Apache 2.0 + LLVM exception | 17+ | ✅ Yes — LLVM exception permits linking |
| cocotb (testbench) | LGPL 2.1+ | Any stable | ⚠️ See §2.3 |
| pytest (testing) | MIT | Any stable | ✅ Yes |
| Typer (CLI) | MIT | Any stable | ✅ Yes |
| axum (cache HTTP) | MIT | Any stable | ✅ Yes |
| serde (serialization) | MIT / Apache 2.0 dual | Any stable | ✅ Yes |
| sled (embedded DB) | MIT | Any stable | ✅ Yes |
| ninja-build | Apache 2.0 | Any stable | ✅ Yes |
| CMake | BSD 3-clause | Any stable | ✅ Yes (in build docs only) |
| VCD writer (own code) | MIT | — | N/A |
| IR layer (own code) | MIT | — | N/A |
| CLI orchestrator (own code) | MIT | — | N/A |
| Build service (own code) | MIT | — | N/A |
| Runtime engine (own code) | MIT | — | N/A |
| Cache service (own code) | MIT | — | N/A |

**Total permissive-licensed components: 16**

---

### 1.2 Conditional/Restricted Licenses (Requires Analysis)

| Component | License | Risk Level | Conditions |
|-----------|---------|------------|------------|
| Verilator (external process) | GPL v2 | ⚠️ MEDIUM | Must run as separate process; never linked |
| Yosys (potential future use) | BSD 2-clause | ✅ LOW | Attribution only; no linkage concerns |
| OpenLane 2 (future use) | BSD 3-clause | ✅ LOW | Attribution only; separate process |

---

### 1.3 Prohibited Licenses (Cannot Be Used)

| License | Reason for Exclusion | Examples |
|---------|---------------------|----------|
| GPL v3 (strict) | Viral license; would require whole product to be GPL v3 | Icarus Verilog |
| AGPL | Network-use trigger expands viral clause | Some web-based EDA tools |
| Proprietary | Cannot inspect, modify, or redistribute | Synopsys VCS, Cadence Xcelium |
| SSPL | Server-side use restrictions | Some cloud-hosted tools |

---

## 2. Conflict Analysis

### 2.1 GPL v2 — Verilator External Process Boundary (CRITICAL)

**Risk:** If Verilator's compiled C++ is linked into the DevSil binary, the GPLv2 license of Verilator would propagate to the entire combined work, requiring DevSil to be released under GPLv2. This would conflict with the intended MIT license for DevSil core components.

**Mitigation:** 
- Verilator runs exclusively as an **external subprocess** spawned via `std::process::Command`
- Communication occurs via stdin/stdout pipes (text protocol)
- No shared memory, no dlopen, no direct library linking
- Separation boundary explicitly documented in COMP-BACKEND-01

**Compliance verification:** The boundary must be tested periodically to ensure no accidental linking creeps in during development. Static analysis (`nm`, `objdump`) of the final binary should confirm no Verilator symbols are present.

---

### 2.2 LGPL 2.1+ — cocotb Testbench Integration

**Risk:** cocotb is LGPL licensed. Linking LGPL code into a proprietary product requires providing object files (not source) for the LGPL portion so users can relink.

**Mitigation:**
- cocotb runs as a **Python process** communicating with the DevSil simulator binary via subprocess
- Python testbench code (LGPL-covered) is separate from the C++ simulator binary (MIT)
- The boundary is the OS process boundary — no DLL loading, no static linking
- Users can modify/relink cocotb independently

**Attribution requirement:** Include cocotb LICENSE file and attribution notice in distribution documentation.

---

### 2.3 Apache 2.0 + LLVM Exception — LLVM Linking

**Risk:** Standard Apache 2.0 has a patent grant clause but is compatible with most open-source licenses. The LLVM exception specifically addresses the concern that LLVM's license might restrict how downstream products use generated code.

**Assessment:** ✅ **CLEAR TO USE.** The LLVM exception explicitly permits generating code from LLVM without imposing LLVM's license on the generated code. This is the standard arrangement for tools like Clang, llc, and opt.

**Attribution requirement:** Include LLVM LICENSE and NOTICE files in distribution.

---

### 2.4 BSD 3-clause — CMake Build System

**Risk:** None. CMake is only used during build; its license applies to CMake itself, not to generated build artifacts.

**Mitigation:** Document CMake usage in README/build instructions. No license files needed in product distribution.

---

## 3. Attribution Requirements Summary

### 3.1 Distribution Checklist

When distributing DevSil (binary or source release), include:

| File | Contents | Required? |
|------|----------|-----------|
| `LICENSE` | DevSil MIT license | ✅ |
| `NOTICES` | Third-party attributions | ✅ |
| `third-party/slang/LICENSE` | Apache 2.0 text | ✅ |
| `third-party/llvm/LICENSE.TXT` | Apache 2.0 + LLVM exception | ✅ |
| `third-party/cocotb/LICENSE` | LGPL 2.1+ text | ✅ |
| `third-party/pytest/LICENSE` | MIT text | ✅ |
| `third-party/typer/LICENSE` | MIT text | ✅ |
| `third-party/axum/LICENSE-MIT` | MIT text | ✅ |
| `third-party/serde/LICENSE-MIT` | MIT text | ✅ |
| `third-party/sled/LICENSE` | MIT text | ✅ |
| `third-party/ninja/COPYING` | Apache 2.0 text | ✅ |

**Estimated NOTICES file size: ~5–10 pages** covering all third-party component names, versions, and corresponding license texts.

---

### 3.2 Version Tracking

All third-party dependency versions must be recorded in:
- `dependencies.lock` (JSON): component name, version, hash, license
- `docs/licenses/third-party-licenses.md`: human-readable attribution table

This enables auditability and license compliance verification at any point.

---

## 4. License Compliance Plan

### 4.1 Automated Checks (CI Pipeline)

Add to `.github/workflows/license-check.yml`:
```yaml
- name: Check third-party licenses
  run: |
    python scripts/validate_licenses.py --allowed APACHE-2.0 MIT BSD-3 CLANG-exception LGPL-2.1+
    python scripts/generate_notices.py --output docs/licenses/NOTICES
```

The script validates that every dependency's license is in the approved list and generates the NOTICES file.

### 4.2 Quarterly Audit

ECC process requires quarterly review of:
- New dependency additions
- License changes in existing dependencies
- Changes to our own license obligations

---

## 5. Risk Summary Matrix

| Risk ID | Component | License | Severity | Status | Mitigation |
|---------|-----------|---------|----------|--------|------------|
| L1 | Verilator | GPL v2 | 🔴 HIGH | Controlled | External process only; never linked |
| L2 | cocotb | LGPL 2.1+ | 🟡 MEDIUM | Controlled | Python subprocess boundary |
| L3 | LLVM | Apache 2.0 + exception | 🟢 LOW | Clear | Exception permits use |
| L4 | Slang | Apache 2.0 | 🟢 LOW | Clear | Standard permissive license |
| L5 | All others | MIT/BSD | 🟢 LOW | Clear | No restrictions |
| L6 | Future dependencies | TBD | 🟡 MEDIUM | Procedural | CC gate required for new deps |

---

## 6. Foundational Policy

**New third-party dependencies require Architect sign-off before inclusion.** The sign-off checklist:
1. Is the license in the approved list (Apache 2.0, MIT, BSD-2/3, LLVM exception, LGPL with subprocess boundary)?
2. Does the license impose any attribution requirements?
3. Could the license create derivative work concerns?
4. Is there a permissive alternative available?

Any dependency failing this check requires explicit Founder approval with documented justification.

---

*Tagged: Finding (license analysis)*
*Policy: Foundational — applies to all future dependency decisions*
