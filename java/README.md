# Java — daily projects

Java implementations of the daily projects. Each day lives in its own folder with plain
`javac` sources and a `Makefile`; nothing outside the JDK is required (the tests are a small
harness, not JUnit).

## Days

| Day | Project                                 | Concepts                                                          | Checks |
|-----|-----------------------------------------|-------------------------------------------------------------------|--------|
| 001 | [Unit converter](day-001-unit-converter) | records, enums, `LinkedHashMap` registries, exceptions, `String.format`, a testable CLI | 178 |
| 002 | [Text statistics analyser](day-002-text-statistics-analyzer) | code point arrays, records as values, `CharsetDecoder` in REPORT mode, a code-point `Comparable`, in-process CLI tests | 95 |
| 003 | [CSV parser and column aggregator](day-003-csv-parser-aggregator) | RFC 4180 state machine over `int[]` code points, immutable records, fixed-point `long` arithmetic, explicit UTF-8 output, an in-process CLI harness | 190 |
| 004 | [Strict JSON reader, path query and tree summary](day-004-json-reader) | recursive-descent RFC 8259 parser over `int[]` code points, record-based value tree, literal numbers with decimal-string exact comparison, surrogate pairs, BOM, `--path` lookup, deterministic summary reports | 242 |
| 005 | [Layered INI config parser and summary](day-005-ini-config-parser) | line-oriented grammar with code-point columns, records for the parsed file and mutable objects for the merged view, lexical typing without `parseInt`, layered overrides, longest-section query resolution, `-Xlint:all` clean builds | 227 |

## Requirements

JDK 17 or newer. The code uses records and pattern matching for `instanceof`, so a JDK 8
toolchain will not compile it.

## Running a day

```bash
cd day-001-unit-converter
make build            # javac -d out src/*.java
make run              # java -cp out Main   (interactive)
make test             # java -cp out UnitConverterTest
java -cp out Main 10 km mi

cd ../day-002-text-statistics-analyzer
make run              # reports on samples/sample.txt
make test             # java -cp out TextStatisticsTest

cd ../day-003-csv-parser-aggregator
make run              # profiles samples/sample.csv
make test             # java -cp out CsvAggregatorTest

cd ../day-004-json-reader
make run              # summarizes samples/sample.json
make test             # java -cp out JsonReaderTest
./run.sh --path owner.name samples/sample.json

cd ../day-005-ini-config-parser
make run              # summarizes samples/sample.ini
make test             # java -cp out IniConfigTest
./run.sh -o samples/sample.local.ini samples/sample.ini
./run.sh -g server.port samples/sample.ini
```

Without `make`:

```bash
mkdir -p out && javac -encoding UTF-8 -d out src/*.java
java -cp out Main 10 km mi
java -cp out UnitConverterTest
```

## Conventions

- Sources in `src/`, compiled classes in `out/` (never committed).
- `camelCase` methods, `PascalCase` types, `UPPER_SNAKE` constants.
- Javadoc on every public type and method; no dependency injection frameworks for a
  program this size.
- Entry point `Main` delegates all logic to the tested core class, so the CLI is testable
  without starting a process.
