# Python — daily projects

Python implementations of the daily projects. Each day lives in its own folder and is
self-contained: standard library only, no shared modules, no virtual environment needed.

## Days

| Day | Project                                              | Concepts                                                        | Tests |
|-----|------------------------------------------------------|-----------------------------------------------------------------|-------|
| 001 | [Unit converter](day-001-unit-converter)              | lookup tables, input validation, custom exceptions, argparse, `unittest` | 35 |
| 002 | [Text statistics analyser](day-002-text-statistics-analyzer) | code points versus UTF-8 bytes, strict decoding, module split, hand-written CLI, deterministic reports | 91 |
| 003 | [CSV parser and column aggregator](day-003-csv-parser-aggregator) | RFC 4180 state machine, quoted fields and escaped quotes, fixed-point decimals, checked sums, type inference, positional errors | 209 |
| 004 | [Strict JSON reader, path query and tree summary](day-004-json-reader) | recursive-descent RFC 8259 parser, six-kind node tree, literal numbers with exact decimal comparison, UTF-16 surrogate pairs, strict UTF-8 + BOM, `--path` query language, deterministic tree summary | 244 |
| 005 | [Layered INI config parser and summary](day-005-ini-config-parser) | line-oriented grammar, whole-line comments vs values, double- and single-quoted strings with escapes, lexical type inference without parsing, layered overrides, longest-section query resolution, `file: line N, column M` errors | 246 |

## Requirements

Python 3.9 or newer. Only the standard library is used.

## Running a day

```bash
cd day-001-unit-converter
python3 converter.py 10 km mi      # one-shot
python3 converter.py               # interactive
python3 -m unittest -v             # test suite

cd ../day-002-text-statistics-analyzer
python3 -m textstats --top 5 samples/sample.txt
python3 -m unittest -v

cd ../day-003-csv-parser-aggregator
python3 -m csvagg --stats samples/sample.csv
python3 -m csvagg -d ';' --json samples/stores.csv
python3 -m unittest -v

cd ../day-004-json-reader
python3 -m jsonread samples/sample.json
python3 -m jsonread --path owner.name samples/sample.json
python3 -m jsonread --json samples/sample.json
python3 -m unittest -v

cd ../day-005-ini-config-parser
python3 -m iniconf samples/sample.ini
python3 -m iniconf -o samples/sample.local.ini samples/sample.ini
python3 -m iniconf -g server.port samples/sample.ini
python3 -m iniconf --json samples/sample.ini
python3 -m unittest -v
```

## Conventions

- `snake_case` for functions and variables, `PascalCase` for classes.
- Type hints on public functions; `from __future__ import annotations` so they stay cheap.
- Failures raise `ValueError` subclasses with a message meant for a human.
- Tests use `unittest` discovery from the day folder, so `python3 -m unittest` finds them
  with no configuration.
