# C — daily projects

C implementations of the daily projects, written as portable C11 with a `Makefile` per day.
The code builds cleanly with `-std=c11 -Wall -Wextra -Wpedantic` under gcc, clang, or any
conforming compiler.

## Days

| Day | Project                                 | Concepts                                                                 | Checks |
|-----|-----------------------------------------|--------------------------------------------------------------------------|--------|
| 001 | [Unit converter](day-001-unit-converter) | structs and static tables, header/source split, buffer-aware string handling, `strtod` parsing, `snprintf` formatting, a zero-dependency test harness | 232 |
| 002 | [Text statistics analyser](day-002-text-statistics-analyzer) | hand-written UTF-8 decoder, code point arrays, `qsort` with a total-order comparator, a growable output buffer, explicit ownership | 139 |
| 003 | [CSV parser and column aggregator](day-003-csv-parser-aggregator) | state machine over `uint32_t[]`, borrowed and owned memory written down in the header, checked 64-bit sums, `qsort` for distinct counts | 187 |
| 004 | [Strict JSON reader, path query and tree summary](day-004-json-reader) | recursive-descent RFC 8259 parser over `uint32_t[]`, tagged node union with recursive ownership, literal numbers compared via decimal-string scales, length-aware UTF-8 strings, `--path` lookup, deterministic summary reports | 262 |
| 005 | [Layered INI config parser and summary](day-005-ini-config-parser) | hand-written UTF-8 decoder/encoder, code points for positions and UTF-8 bytes for storage, ownership written down in the header, layered overrides, longest-section query resolution, UBSan-clean builds | 207 |

## Requirements

A C11 compiler and `make`. On Debian/Ubuntu: `build-essential`; on macOS the command line
tools are enough.

## Running a day

```bash
cd day-001-unit-converter
make                  # builds ./converter
make test             # builds and runs ./test_converter
make run              # sample conversion
make clean            # removes the binaries

cd ../day-002-text-statistics-analyzer
make                  # builds ./textstats
make test             # builds and runs ./test_textstats
make run              # reports on samples/sample.txt

cd ../day-003-csv-parser-aggregator
make                  # builds ./csvagg
make test             # builds and runs ./test_csvagg
make run              # profiles samples/sample.csv

cd ../day-004-json-reader
make                  # builds ./jsonread
make test             # builds and runs ./test_jsonread
make run              # summarizes samples/sample.json

cd ../day-005-ini-config-parser
make                  # builds ./iniconf
make test             # builds and runs ./test_iniconf
make run              # summarizes samples/sample.ini
```

Without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o converter main.c converter.c -lm
./converter 10 km mi
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_converter test_converter.c converter.c -lm
./test_converter
```

## Conventions

- `snake_case` functions, `PascalCase`-free plain structs, `UPPER_SNAKE` macros.
- Public functions live in a header with a doc comment each; module-private helpers are
  `static` in the `.c` file.
- No function prints: results go into caller buffers, failures into an error message, so
  the core is testable and the CLI owns I/O.
- Every buffer write is length-checked; truncation is reported, not ignored.
