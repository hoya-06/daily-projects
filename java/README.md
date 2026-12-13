# Java — daily projects

Java implementations of the daily projects. Each day lives in its own folder with plain
`javac` sources and a `Makefile`; nothing outside the JDK is required (the tests are a small
harness, not JUnit).

## Days

| Day | Project                                 | Concepts                                                          | Checks |
|-----|-----------------------------------------|-------------------------------------------------------------------|--------|
| 001 | [Unit converter](day-001-unit-converter) | records, enums, `LinkedHashMap` registries, exceptions, `String.format`, a testable CLI | 176 |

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
