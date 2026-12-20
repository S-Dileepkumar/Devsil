# SESSION MANAGEMENT POLICY — DevSil + Claude Code

Rules to hold input tokens per task down. Rationale: see
`eda-platform/docs/token-optimization/TOKEN_AUDIT.md` (F1, F2, F5).

## 1. Session hygiene
- **One mission phase = one session.** Run `/clear` between unrelated tasks.
- **Continuing work after a break:** start the session by reading
  `project_state/PROJECT_STATE.md` + `project_state/DECISIONS.md`
  (each <2KB) instead of resuming a 19M-input transcript.
- Use `/compact` only when the *same* task must continue and context
  pressure is real; otherwise `/clear` + re-load `project_state/`.

## 2. Tool-output filtering (mandatory for EDA/build)
Run EDA tooling through the filter; never dump full logs into the chat:
```
python3 eda-platform/tools/filter_eda_log.py <logfile>            # errors/warnings/failures/asserts + 2 lines context
python3 eda-platform/tools/filter_eda_log.py <logfile> -v PATTERN # add a pass-pattern
```
Full logs stay on disk (e.g. `logs/`); cite the path instead of pasting.
Same for ctest: `ctest --output-on-failure -j8 2>&1 | python3
eda-platform/tools/filter_eda_log.py /dev/stdin`.

## 3. File re-reads
- Read a file once; if a later step needs the same region, prefer Grep
  for the specific line over re-Reading the whole file.
- `logs/execution_trace.log` is append-only evidence: append with a
  one-line `>>`, never Read it back unless debugging the trace format.

## 4. project_state/ layout (read these to resume any session cheaply)
| File | Content | Max size |
|---|---|---|
| `PROJECT_STATE.md` | what exists now, build/test status | 2KB |
| `ARCHITECTURE.md` | layer map + IR contract pointer | 3KB |
| `DECISIONS.md` | ADR-style: decision + why + date | 4KB |
| `TASK_STATUS.md` | open/closed tasks, next step | 2KB |
| `TOKEN_OPTIMIZATION_LOG.md` | measured before/after entries | n/a |

Update `TASK_STATUS.md` + `DECISIONS.md` at every phase boundary
(one Edit each), not continuously.

## 5. What NOT to do
- No custom client-side prompt caching — it can change model semantics
  and the gateway already owns that layer (unobservable here).
- Do not disable/delete plugins without a BEFORE_AFTER measurement
  (mission constraint: no deletion; disabling `enabledPlugins` entries
  is reversible and needs user approval — see audit F4).
