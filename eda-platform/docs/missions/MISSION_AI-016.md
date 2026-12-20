# Mission AI-016 — Independent AI Engine (Ollama External Process)

Purpose: mission record per `MISSION_TEMPLATE.md` for `AI-016` (activated after entry gate `T-008`–`T-011` + core EDA tool passed).

- **Objective:** Provide an independent local AI engine (`src/ai/ai_engine.h/.cc`) with model registry, dynamic load/unload, and external-process inference via Ollama — zero external service dependency, zero EDA workload interference.
- **Requirements (IDs):** AI-016 (model registry, lifecycle, external-process boundary)
- **Hardware check (2026-12-21):** 16 CPU cores, 9.7 GiB RAM, `ollama` binary optional at runtime.
- **Tech decisions ratified:**
  1. External process boundary (`ollama` binary / `OLLAMA_BIN`), Apache-2.0 clean.
  2. C++ engine core in `src/ai/`.
- **Validation evidence:**
  - `src/ai/ai_engine.h/.cc` implemented and wired into `src/CMakeLists.txt`.
  - `tests/unit/ai_engine_test.cpp` (`AiEngine_TESTS`) verifies model registry lifecycle and fail-loud behavior when model unloaded or `ollama` missing.
