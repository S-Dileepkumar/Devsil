# ADR-002: CLI Framework Selection

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

The CLI is the user's primary interface to DevSil. It must support subcommands (`init`, `compile`, `sim`, `build`, `regression`, `report`, `profile`), structured JSON output mode (`--json-log`), progress reporting to stderr, and exit-code semantics. The framework choice affects developer velocity, shell-completion quality, and integration with Python test infrastructure.

## Decision

Use **Python Typer** (built on Click) for the CLI:

```python
import typer
from devsil.cli.commands import init, compile, sim, build, regression, report, profile

app = typer.Typer()
app.add_typer(init.app, name="init")
app.add_typer(compile.app, name="compile")
# ... etc
```

Key choices:
- Subcommands implemented as separate Typer apps grouped under the root
- `--json-log` flag set at root level, propagated via Click context
- Progress lines written to stderr using `rich.console.Console(stderr=True)`
- Exit codes mapped explicitly: 0 success, 1 parse error, 2 runtime error, 3 sim failure, 4 timeout

## Consequences

**Benefits:**
- Type-hint-driven command definitions reduce boilerplate vs raw argparse
- Automatic `--help` generation for each subcommand (CLI-008 satisfied)
- Rich library provides progress bars and structured stderr output with minimal code
- Python-native — no second-language learning curve for test writers
- Easy to spawn subprocesses for cocotb pytest invocation

**Costs/Risks:**
- Typer adds ~50 ms cold-start penalty; mitigated by NFR-PERF-001 target of 3 s total (headroom sufficient)
- Limited compared to full Rust-based CLIs (e.g., clap) for ultra-low-latency scenarios — not a concern for MVP

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Click directly | Less type-safety; manual argument validation required |
| Python Argparse | Verbose, no auto-help generation, no rich formatting |
| Rust `clap` with Python shim | Adds unnecessary FFI boundary for a cold-start-sensitive component |
| Go Cobra | Forces Go deployment for a thin CLI wrapper around Python processes |

---

*Status: PROPOSED — Awaiting Founder approval.*
