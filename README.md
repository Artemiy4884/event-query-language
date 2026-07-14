# EQL — Event Query Language

A rule-based domain-specific language and interpreter for finding temporal
patterns in sets of event sequences, written from scratch in C++20 with no
external dependencies. Developed as part of a Master's thesis, *Rule-Based
Language for Querying Event Sequence Sets* (Wrocław University of Science
and Technology, 2026).

EQL lets you declare typed event schemas, define reusable, channel-parameterised
patterns, and search for sequences of events that occur in a specified order,
optionally within a bounded time span (the `WITHIN` constraint). See
`examples/queries/` for complete, runnable programs.

## Building

Requires CMake 3.20+ and a C++20 compiler (developed and tested with Clang 15+).

```bash
cmake -B build
cmake --build build
```

## Running

```bash
./build/eql <query_file.eql> [--quiet]
```

`--quiet` suppresses per-incident output and prints only the final incident
count — useful for scripting or benchmarking, since printing every matched
incident can otherwise dominate wall-clock time on large result sets.

## Examples

`examples/queries/` contains the query programs from the thesis's experiments,
paired with the datasets in `examples/data/`. Run any of them from the repo
root, e.g.:

```bash
./build/eql examples/queries/exp1_bullish_candle.eql
# -> 126 incidents

./build/eql examples/queries/exp4_within.eql --quiet
# -> 301

./build/eql examples/queries/exp5b_same_day_real.eql --quiet
# -> 85   (cross-channel pattern on real S&P 500 / VIX market data)
```

| Query | Demonstrates | Incidents |
|---|---|---|
| `exp1_bullish_candle.eql` | Single-condition filter | 126 |
| `exp2_bullish_sequence.eql` | Unconstrained 3-step `Seq` | 325,500 |
| `exp3_reversal.eql` | Multi-rule `AND` composition | 7,449 |
| `exp4_within.eql` | `WITHIN` temporal constraint | 301 |
| `exp5_cross_channel_real.eql` | Cross-channel `Seq`, real market data | 34 |
| `exp5b_same_day_real.eql` | Cross-channel joint condition, real market data | 85 |

`ALPHA.csv` / `BETA.csv` are synthetic OHLCV datasets with embedded ground-truth
patterns (see the thesis, Chapter 6). `SP500_real.csv` / `VIX_real.csv` are real
daily closing levels from FRED (Federal Reserve Economic Data), series `SP500`
and `VIXCLS`.

## Architecture

```
Source text → Lexer → Token stream → Parser → AST
                                       → Semantic Analyser → Validated AST
                                       → Engine → Incidents
```

| Module | Responsibility |
|---|---|
| `src/lexer/` | Hand-written lexer: source text → typed token stream |
| `src/parser/` | Recursive-descent parser: tokens → AST |
| `src/semantic/` | Name resolution, structural checks, type-compatibility checks |
| `src/data/` | Schema-driven CSV loader |
| `src/engine/` | Backtracking pattern-matching engine |
| `main.cpp` | CLI entry point wiring the pipeline together |

## Language at a glance

```
event Candle {
    start_time: u64    end_time: u64
    open: f64          close: f64
}

pattern bullish_candle (C1) -> Candle {
    rule r1 {
        C1->Candle.close > C1->Candle.open
    }
}

LOAD "examples/data/ALPHA.csv" as ALPHA
FIND bullish_candle IN (C1: ALPHA) [1672617600:1703980800]
```

See the thesis for the complete formal grammar, semantics, and experimental
evaluation, including a comparison against DuckDB (SQL) and Esper (CEP).
