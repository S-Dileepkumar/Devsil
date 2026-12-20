# DevSil — Future Mission Scope: AI Intelligence Platform

**Status:** DEFERRED — all missions below are future scope.
**Entry gate:** the actual EDA tool ships first. Concretely: T-008…T-011
COMPLETED and green (smart rebuilds, LLVM backend, multi-language IR,
coverage). T-012…T-015 may proceed on their own track; they do not block or
gate the AI scope. No AI work starts before the gate, per founder decision
2026-12-06 ("make all the AI related missions into future mission scope,
and should be only done after producing a actual eda tool").

Supersedes: nothing (new file). No AI-related missions exist on
`TASK_BOARD.md` today; this file defines them in dormant state.

## Rationale

- Simulation results are free ground truth: pass/fail from the EDA tool is
  the evaluation signal continuous learning (AI-019) needs. A dead platform
  produces no training data — the gate also serves the AI roadmap.
- Primary-goal caveat (recorded): local open-weight models trail frontier
  models on RTL generation/debugging. AI-019 (fine-tuning) is the long pole
  that closes that gap; treat it as research-intensive, not engineering.

## Proposed tech decisions (defaults chosen at planning; ratify at activation)

1. **Local runtime:** Ollama as external process (proven Verilator-pattern,
   Apache-2.0 boundary, user-managed models, swappable). Alternative:
   llama.cpp in-process.
2. **Language split:** C++ engine/orchestration core; Python sidecar for
   REST/gRPC API, Python SDK, and training infra.
3. **Learning scope:** dataset curation + eval harness + LoRA fine-tuning on
   local models; training is resource-isolated from active EDA workloads.
4. **API surface:** OpenAI-compatible REST (`/v1/chat/completions` +
   `/v1/eda/*`) with SSE streaming first; gRPC later.

Open at activation: hardware check (VRAM/CUDA) determines realistic local
model sizes.

## Future missions (dormant)

All P3 until gate passes, then re-rank P0/P1. Dependencies within scope are
listed; all depend on the gate.

| ID | Mission | Deps within scope | Notes |
|----|---------|-------------------|-------|
| AI-016 | Independent AI engine: model registry, dynamic load/unload, inference, versioning, resource mgmt | — | Ollama external-process adapter; same boundary pattern as Verilator |
| AI-017 | External AI connectivity: multi-provider, user-supplied API keys (store/test/connect/disconnect) | AI-016 | No DevSil dependency on any external service |
| AI-018 | Hybrid intelligence: route across local + specialized + external + local engineering knowledge; compare/validate responses | AI-016, AI-017 | RAG over EDA results; no weight-merging assumption |
| AI-019 | Continuous learning: approved datasets, eval, fine-tune (LoRA), benchmark, deploy | AI-018 | Training isolated from inference; no auto-training on proprietary designs |
| AI-020 | AI API service: OpenAI-compatible REST + SSE, auth, rate limiting, Python SDK; gRPC later | AI-016 | Exposes DevSil as an intelligence service to other tools |
| AI-021 | EDA integration: AI-generated RTL/verification validated by actual simulation before acceptance | AI-016, AI-018 | Simulation is the ground-truth oracle |
| AI-022 | Intelligent model routing: task complexity, latency, HW, context size, API cost | AI-018 | Distinct from hybrid answer-merging; picks one model per task |
| AI-023 | Performance & resource mgmt: VRAM/RAM budgets, model caching, parallelism; EDA workloads unaffected | AI-016 | Hard non-negotiable |
| AI-024 | Security & reliability: credential storage, sandboxing, request isolation, audit logs, user-controlled retention | AI-016, AI-017 | AI-generated commands never auto-execute |
| AI-025 | AI user interface: model mgmt, config, connectivity, usage monitoring | AI-016, AI-020 | Post-gate; reuses T-015 GUI track if started |

Activation procedure: on gate pass, (1) ratify the 4 tech decisions,
(2) run hardware check, (3) re-rank priorities, (4) create mission files
per `MISSION_TEMPLATE.md` and add rows to `TASK_BOARD.md`, (5) write the
AI design docs (AI_ENGINE_DESIGN, HYBRID_AI_DESIGN, MODEL_TRAINING,
API_SPECIFICATION) at that time — not now.
