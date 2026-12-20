# ARCHITECTURE — DevSil (one page)

Layers (interfaces defined, isolated):
- Frontend: Slang (Apache 2.0) → `src/frontend/slang_adapter.cc` (real) /
  `stub_frontend.cc` (DEV_SIL_FRONTEND_STUB).
- IR: `src/core/ir.h` — the contract; elaboration passes in `src/core/`
  must stay re-entrant (concurrent sim).
- Backend: LLVM 18.1.3 `src/compiler/llvm_machine_emitter.cc` → .o + .s;
  `CacheBackend` (`src/compiler/cache.h`) — T-008, SHA-256 keyed artifacts
  under XDG cache dir, gated on `DEV_SIL_SMART_REBUILDS`.
- Runtime: `src/runtime/` — native engine (delta-cycle scheduler) or
  external-process Verilator (GPLv2 boundary; never linked).
- CLI: `src/main.cpp` — report mode vs `--sim` mode; `Status::CacheHit`
  already in `compiler::CompileResponse` (Phase 4 hook point).

Key rule: never link Verilator into DevSil binaries.
