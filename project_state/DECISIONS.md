# DECISIONS — DevSil

- 2026-12-08: Removed `CLAUDE_CODE_AUTO_COMPACT_WINDOW=102400` from
  `~/.claude/settings.json` (backup `settings.json.bak-20261208`).
  **Why**: 16 forced compactions in one ~3h window measured; churn is the
  top input-token driver (TOKEN_AUDIT F1).
- 2026-12-08: No client-side prompt caching / prompt mutation. **Why**:
  gateway owns caching; cache fields are all-zero in tracker (0/210);
  mutation risks changing model semantics (mission constraint).
- 2026-12-08: Plugin disabling deferred to user approval. **Why**: mission
  forbids deletion; disabling is reversible but changes available
  commands — must be measured before/after, not guessed (TOKEN_AUDIT F4).
- 2026-12-08: **APPROVED + APPLIED**: 5 low-value plugins set `false` in
  `enabledPlugins` (reverse-engineering, skill-creator, code-simplifier,
  frontend-design, claude-md-management). Kept: claude-memory,
  superpowers, ponytail, ecc. No plugin deletion. Backup:
  `~/.claude/settings.json.bak-pre-plugin-disables`. Measured removal:
  44 plugin SKILL.md files off the injection pool; verify per-turn
  payload drop with usage_summary.py after 2 sessions (plan item 6/7).
- 2026-12-08 (carry): T-009 Phase 4 design — cache key material will come
  from `CompileOptions` (planned new field), computed in main.cpp, not
  inside the emitter (emitter only has IR, key needs source paths).
