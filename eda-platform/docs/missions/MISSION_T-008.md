# Mission T-008 — Smart Rebuilds: Incremental Compilation with Dependency Tracking

Purpose: mission record per MISSION_TEMPLATE.md for T-008 (§15 of the EDA project document).

- **Objective:** Implement incremental compilation with dependency DAG analysis and content-addressed caching to enable partial rebuilds. When one small block is modified, only that block recompiles while all dependent binaries are reused. Cache key = `SHA-256(hash(src/main.cpp) || sorted_hash(tests/specimens/*.sv) || hash(CMakeLists.txt) || compiler_flags)`. Stored under `~/.cache/devsil/<sha>/`. Fallback to full rebuild when cache miss. Gate behind CMake define `DEV_SIL_SMART_REBUILDS`.

- **Requirements (IDs):** INF-001 (build graph from dependencies), INF-003 (content-addressed cache key), INF-004 (cache GET/PUT)

- **Scope:**
  - Dependency graph construction from module-instance dependencies
  - Content-addressed cache key derivation from SHA-256 of inputs
  - Cache storage and retrieval mechanism
  - Integration with existing CMake build system
  - CLI support for `--rebuild` mode with cache validation

- **Out of scope:**
  - Cache eviction policies (LRU deferred to INF-005)
  - Distributed cache sharing
  - Build session persistence (INF-006 deferred)

- **Architecture constraints:**
  - C++20, RAII, 4-space indent, Allman braces, 100 cols
  - No raw new/delete
  - Additive changes to build infrastructure

- **Assigned workers:** build-infrastructure-engineer (CMake), sim-engineer (cache layer), qa-regression-engineer (tests)

- **Task breakdown:**
  1. Implement dependency DAG analysis in `src/compiler/dependency_analyzer.h`
  2. Add content-addressed cache key generation in `src/compiler/cache.h`
  3. Integrate cache GET/PUT with CMake build flow
  4. Add CLI `--rebuild` flag support in `src/main.cpp`
  5. Write tests for cache validation and dependency tracking

- **File ownership:** `src/compiler/`, `CMakeLists.txt`, `src/main.cpp`, `tests/unit/`

- **Dependencies:** T-007 (requires native engine infrastructure to validate incremental builds)

- **Implementation plan:**
  - **Phase 1:** Dependency DAG analysis - traverse module hierarchy, build directed edges via Slang AST (instance graph). Output: `DepDAG` struct in `src/compiler/dependency_analyzer.h`.
  - **Phase 1.5:** Content-addressed cache key derivation — implement `compute_cache_key()` using OpenSSL SHA-256 of concatenated file hashes: `hash(src/main.cpp)`, sorted `hash(tests/specimens/*.sv)`, `hash(CMakeLists.txt)`, plus compiler flags (`CMAKE_BUILD_TYPE`, `-DCMAKE_CXX_FLAGS`). Store result as 64-char hex digest. Gate behind CMake define `DEV_SIL_SMART_REBUILDS`.
  - **Phase 2:** Cache storage layer — implement `CacheBackend` interface in `src/compiler/cache.h`; default filesystem backend stores artifacts under `~/.cache/devsil/<sha>/` as `<top_module>.o` or `DevSil` binary; provide stub no-op fallback when `DEV_SIL_SMART_REBUILDS` undefined.
  - **Phase 3:** CMake integration — add custom command `compute_cache_key` at configure-time writing `.cache_key` to build dir; post-build hook writes artifact hash file; on reconfigure, compare keys before invoking `make` targets.
  - **Phase 4:** CLI flags - add `--rebuild` to force-cache-bypass in `src/main.cpp`; add `--cache-status` reporting hit/miss in JSON summary; wire into `main.cpp` after IR report block.

- **Test plan:**
  - `ctest` green: `dependency_analyzer_test`, `cache_test`
  - Integration: modify single specimen, verify other specimens skip rebuild
  - Cache validation: identical inputs produce same key; different inputs produce different key

- **Validation evidence:**
  - `ctest --test-dir build -R "Cache_TESTS|DependencyAnalyzer_TESTS"` → `100% tests passed, 0 tests failed out of 2` (2026-12-06).
  - Full `ctest`: 5 pre-existing failures in `NativeEngine_TESTS` / `NativeAutoClock_TESTS` — documented in `TASK_BOARD.md` T-P0 row (2026-12-05, adapter empty `always_ff` body extraction), unrelated to T-008 file ownership (`src/compiler/`, CMake, `src/main.cpp`).
  - Phase 3 CMake integration (2026-12-06): `cmake -S . -B build` writes `build/.cache_key` (`e5542edf942a1105cee0019837843db5f9dba12774057be904da40a334cfc1db`); stable reconfigure is silent; changed specimen prints "DevSil cache key changed; full rebuild required (old → new)". `cmake --build build --target DevSil` runs the post-build hook, storing `~/.cache/devsil/<key>/DevSil.o` + `DevSil.sha256`.
  - CLI smoke (`./build/src/DevSil tests/specimens/adder.sv --cache-status`): `{"cache_enabled": true, "rebuild_forced": false, "cache_hit": true}` after build; `--rebuild` → `"rebuild_forced": true, "cache_hit": false`.
  - Content addressing: appending a comment to `tests/specimens/adder.sv` changed the key (`e5542edf…` → `37e68765…`); reverting restored the original key and cache hit.
  - Key derivation: single source of truth — CMake bakes `DEV_SIL_CACHE_KEY` (recipe mirrors `CacheBackend::compute_cache_key`), CLI GET uses it; AST-derived `dag.cache_key` retained only as fallback when the define is absent.

- **Independent review:** `code-reviewer` pass (2026-12-06) — **PASS-WITH-FINDINGS, no CRITICAL; INF-001/INF-003/INF-004 all SATISFIED**. Baked-key consistency verified end-to-end (`.cache_key` = baked define = cache dir name); CMake vs C++ key recipes cross-checked structurally identical. Findings 1–3 fixed immediately: (1) `compute_cache_key` out-of-class definition marked `inline` (latent ODR violation on second TU include); (2) `sha256_utils.h` OpenSSL include gated behind `DEV_SIL_SMART_REBUILDS` (restores stub-mode compilability when OpenSSL absent); (3) `cache_dir_for_key` null-`HOME` guard → falls back to temp dir; `exists()`/`get()` now use `error_code` overloads. Accepted MVP limitations / deferred: (4) `dependency_analyzer_test` has no behavioral DAG coverage against a real Slang compilation (AST-key fallback path untested); (5) key material concatenates raw contents without separators — collision-prone in edge cases and deviates from the mission's per-file-hash recipe (both implementations agree, no drift); (6) cache PUT is non-atomic `COPY_FILE` — concurrency race only matters once a restore path lands; (7) `noexcept` on allocating/I-O functions; (10) `cache_test` writes the real user cache instead of a temp `XDG_CACHE_HOME`; (11) `CMAKE_BUILD_TYPE` empty on multi-config generators; (12) specimen content edits need a reconfigure to change the key (`file(GLOB)` without `CONFIGURE_DEPENDS`); (13) `#else` AST-key GET fallback is diagnostic-only (never hits — PUT always writes CMake key); (14) `--cache-status` ignored in sim mode, banner line precedes JSON.

- **Review-fix pass (2026-12-07, "fix all the bugs"):** findings 4–14 from the review pass fixed or dispositioned; regression evidence: full ctest **11/11 passed** (incl. NativeVerilatorParity_TESTS 101.71s), cache_test **7/7**, dependency_analyzer_test **6/6**. Per finding: (4) behavioral DAG coverage added — RED-verified `BuildDependencyDagMissingModuleRecorded` test + `build_dependency_dag` fix preserving a missing module's record instead of erasing it; (5) key material now length-prefixed (`len:content` per field) in **both** `cache.h` and `devsil_cache.cmake`, byte-identical scheme, and an unopenable source now fails loudly (`std::runtime_error`) instead of silently producing a stale key — collision test `ComputeCacheKeyAmbiguousConcatCollides` passes; (6) cache PUT made atomic (temp file + `file(RENAME)` replace); (7/8/9) `noexcept` removed from allocating/I-O functions (`compute_cache_key`, `cache_dir_for_key`, `sha256_detail::hex`); (10) `cache_test` SetUp redirects `XDG_CACHE_HOME` to the test temp dir (no real user-cache writes); (11) mitigated: single production key-derivation point (CMake-baked key; C++ recipe test-only), multi-config-generator caveat stands; (12) `file(GLOB ... CONFIGURE_DEPENDS)` so specimen edits change the key without a manual reconfigure; (13) `#else` AST-key GET branch documented as diagnostic-only; (14) report-mode cache block documented (JSON consumers split on the `--- CACHE STATUS ---` marker) and `--cache-status` in sim mode now rejected with an explicit error. Expected consequence observed: scheme change altered the baked key → one-time "cache key changed; full rebuild required" STATUS at reconfigure (not an error).

- **Integration:** integration-release-manager validation pass (2026-12-06) — **INTEGRATION-VALIDATED, no issues**. Verified empirically: cache entry persists across two full reconfigure+rebuild cycles (stable key `e5542edf…`, silent reconfigure, `cache_hit: true` both cycles); POST_BUILD PUT is idempotent on forced relink and reproducible (relinked binary hash `bbb288be9677e8d7a28af3a2d0f731c5946c06bf43a5a2d875f5e4cfaa8c85ab` identical to cached `DevSil.o`); `DevSil.sha256` matches `sha256sum` of the artifact; `XDG_CACHE_HOME` override honored by the PUT hook (fresh dir populated, main cache untouched); T-008 regression gate 2/2. Note: POST_BUILD hook does not re-fire on up-to-date (no-relink) builds — expected CMake behavior; note also: restore-from-cold-cache (rebuild with binary deleted, cache populated) not exercised.

- **Known limitations:** Single-machine cache only; no distributed/shared cache

- **Deliverables:** Incremental rebuild capability; dependency tracking; content-addressed cache

- **Founder approval gate:** GATE 2 (architecture/tech/MVP) — **APPROVED** (founder, 2026-12-07). T-010/T-011 unblocked.

## Scope decision log

- T-009 (Native Code Comp) deferred to post-MVP; T-008 focused on build-time optimization only
- Cache eviction (INF-005) deferred to T-011 milestone
- Source: _possible_features_list_ category "Speed & Engine Tricks" → "Smart Rebuilds"