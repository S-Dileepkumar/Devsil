# DevSil - High-Performance EDA Platform

A modular RTL compilation and simulation environment.

## Engineering Standards

- **Correctness first:** Do not optimize until demonstrated correct.
- **Specification-driven:** All architectural changes must be documented in `docs/architecture/` and approved.
- **Test-First:** Major features require an associated test plan in `tests/` before implementation.
- **Modularity:** Keep frontend (Slang), IR, Backend (LLVM), and Runtime (C++/Rust) isolated via defined interfaces.

## Workflow

1. **Plan:** Document intent and approach in `docs/roadmap/`.
2. **Review:** Peer review the design (using ECC agents).
3. **Approve:** Founder approval on architecture.
4. **Implement:** Small, verifiable changes.
5. **Verify:** Run regressions.
