# Daily Projects

Three programs a day — one in **Python**, one in **Java**, one in **C** — written to grow
from small command-line utilities into data structures, algorithms, systems and network
tools, APIs, and complete applications.

Each day solves **the same problem three times**, once in each language. Putting the three
versions next to each other makes the differences between a dynamic language, a statically
typed JVM language, and a manual-memory systems language visible in the code itself: how
data is modelled, how errors travel, and what a test costs to write.

## Why this repository exists

- **Consistency.** One complete, working project every day beats one abandoned large one.
- **Depth.** Every project ships with input validation, readable error messages, automated
  tests, and a README that explains the design — not just a file that runs once.
- **Comparison.** The same specification in three languages, held to the same observable
  behaviour, is a compact way to practise each language on its own terms.
- **Growth.** Complexity increases over time: CLI utilities → data structures and
  algorithms → file, system and network tools → APIs → full applications.

## Repository layout

```
daily-projects/
├── python/
│   └── day-001-unit-converter/
├── java/
│   └── day-001-unit-converter/
├── c/
│   └── day-001-unit-converter/
└── README.md
```

One folder per day, named `day-NNN-<slug>`, inside the folder of its language. Every day
folder contains the source, its tests, and a `README.md` with the problem, the design, the
commands, and sample output.

## Progress

| Day | Date       | Project        | Python                                                       | Java                                                     | C                                                 |
|-----|------------|----------------|:------------------------------------------------------------:|:--------------------------------------------------------:|:-------------------------------------------------:|
| 001 | 2026-12-13 | Unit converter | [✅](python/day-001-unit-converter)                           | [✅](java/day-001-unit-converter)                         | [✅](c/day-001-unit-converter)                     |

Legend: ✅ implemented, tested and documented · 🚧 in progress · — not started.

### Day 001 — Unit converter

The same converter in three languages: length, mass, temperature and volume, with unit
aliases, strict numeric input validation, a one-shot CLI, an interactive mode, and an
automated test suite in each language.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`converter.py`](python/day-001-unit-converter/converter.py) | `python3 -m unittest` | 35 tests pass |
| Java 17+ | [`src/Main.java`](java/day-001-unit-converter/src/Main.java) | `java -cp out UnitConverterTest` | 178 checks pass |
| C11 | [`main.c`](c/day-001-unit-converter/main.c) | `make test` | 232 checks pass |

All three print exactly the same result for the same input:

```
$ python3 converter.py 10 km mi
10 km = 6.21371 mi

$ java -cp out Main 10 km mi
10 km = 6.21371 mi

$ ./converter 10 km mi
10 km = 6.21371 mi
```

## Running anything

Each day's `README.md` has the exact commands; the tools each language needs:

### Python

```bash
cd python/day-001-unit-converter
python3 converter.py 10 km mi          # one-shot
python3 converter.py                    # interactive
python3 -m unittest -v                  # tests
```

Python 3.9 or newer, standard library only.

### Java

```bash
cd java/day-001-unit-converter
make run                                # compiles into out/ and runs
make test                               # compiles and runs the test suite
java -cp out Main 10 km mi              # after make build
```

A JDK 17 or newer (the code uses records and `instanceof` patterns). No external
dependencies — the test suite is a small harness instead of JUnit, so a bare JDK is enough.

### C

```bash
cd c/day-001-unit-converter
make                                    # builds ./converter
make test                               # builds and runs ./test_converter
make run                                # sample conversion
```

A C11 compiler (`cc`, `gcc` or `clang`) and `make`. The code builds cleanly with
`-std=c11 -Wall -Wextra -Wpedantic`.

## Conventions

- Folder names are `day-NNN-<slug>`; the number is zero-padded so the folders sort.
- Each project is self-contained: no shared library, no cross-day imports.
- Every project validates its input and reports errors without crashing, and every project
  has tests that run with one command.
- Build artefacts (`.class`, `.o`, binaries, `__pycache__`, `out/`) are never committed;
  see [`.gitignore`](.gitignore).
- The three implementations of a day share one specification and one output format. Where a
  language forces a difference, the day's README says so.

## Roadmap

The direction is deliberate, not a schedule:

1. **CLI utilities and text processing** — converters, parsers, small calculators.
2. **Data structures and algorithms** — lists, trees, graphs, sorting and searching, with
   complexity notes.
3. **Files, systems and networks** — file formats, processes, sockets, a tiny HTTP server
   or client.
4. **APIs and applications** — a REST service and a small application around it.

Each step keeps the same shape: one Python project, one Java project, one C project, all
tested and documented.
