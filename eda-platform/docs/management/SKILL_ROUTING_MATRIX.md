# DevSil — Skill Routing Matrix

| Task Category | Applicable Skill / Agent / Tool | Trigger Conditions | Required/Optional | Dependencies | Expected Workflow |
|---|---|---|---|---|---|
| **RTL / SystemVerilog** | `superpowers:brainstorming`, `code-reviewer` | Adding/modifying `.sv` design files | Required for new features | Slang AST parser | Brainstorm spec → draft RTL → AST/IR test → review |
| **UVM / Verification** | `superpowers:test-driven-development`, `ecc:cpp-test` | Testbenches, test specs | Required | CTest framework | Write failing test → implement → run ctest green |
| **Architecture / C++** | `superpowers:writing-plans`, `superpowers:brainstorming`, `ecc:architect` | System architecture, interfaces | Required | ADR format, C++20 standard | Brainstorm → ADR/Spec doc → Founder approval → implement |
| **C++ Subsystem** | `superpowers:test-driven-development`, `code-reviewer`, `cpp-reviewer` | Writing C++ core, adapters | Required | C++20, RAII, Allman braces | TDD → implement → `code-reviewer` agent pass |
| **GUI / Visualization** | `superpowers:brainstorming`, `dataviz` | UI panels, graph renderers | Optional (post-MVP) | Qt6 / Web canvas | Design UI spec → component stub → verification |
| **Debugging / Simulation** | `code-debugger`, `superpowers:systematic-debugging` | Crash, test failure, VCD bug | Required | Logs in `logs/` | Systematic root-cause isolate → patch → verify green |
| **Testing & Regression** | `superpowers:verification-before-completion`, `ctest` | Running ctest, integration check | Required | Build tree | Execute build → ctest → integration script → record logs |
| **Security & Compliance** | `security-review`, `ecc:security-reviewer` | Handling input, external tools | Required | GPLv2 boundary rule | Audit boundaries → verify no forbidden links |
| **Documentation** | `superpowers:writing-plans`, `doc-updater` | New missions, status logs | Required | Project markdown standards | Write markdown → check links → log execution |
| **Inventing DSA / Algorithm / Methodology** | `invent-technique`, `superpowers:test-driven-development`, `code-reviewer` | Designing/hand-rolling a non-trivial DSA, algorithm, analysis method, simulation technique, or house coding style/methodology | Required | C++20, RAII, GPL boundary, ctest | Reuse Gate (codebase→std→canonical→GPL-free) → design note → failing test → implement → ctest evidence → register in inventory + routing matrix |
