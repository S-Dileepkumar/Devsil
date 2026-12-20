# DevSil Test Tools

## Regression Test Runner (regress.py)

Multi-threaded regression testing tool for running DevSil simulation across multiple SV files.

### Usage

```bash
./tests/tools/regress.py <devsil_exe> <source1.sv> <source2.sv> ... [options]

Options:
  --jobs N       Number of parallel jobs (default: 4)
  --timeout N    Timeout in seconds per test (default: 60)
  --output DIR   Output directory for results (default: results)
```

### Example

```bash
./tests/tools/regress.py build/src/DevSil tests/specimens/*.sv --jobs 8 --timeout 30
```

### Output

Creates JSON results in `results/results.json` with pass/fail status for each source file.

### Adding New Tests

1. Add `.sv` files to `tests/specimens/`
2. Run regression: `./tests/tools/regress.py build/src/DevSil tests/specimens/*.sv`
3. Check results in `results/results.json`

## Existing Debug/Dump Tools

- `debug_always_comb.cpp` - Debug always_comb block analysis
- `debug_concat.cpp` - Debug concatenation operations
- `debug_ir.cpp` - Debug IR construction
- `dump_always_comb.cpp` - Dump always_comb contents
- `dump_ir.cpp` - Dump IR for files
- `dump_ir_simple.cpp` - Simple IR dump
- `dump_ir_only.cpp` - IR-only dump mode