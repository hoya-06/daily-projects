# Day 001 — Unit converter (Java)

A command-line unit converter for length, mass, temperature and volume. It accepts symbols
(`km`, `lb`, `c`) or plain names (`kilometers`, `pounds`, `celsius`), validates every input
before converting, and reports problems as a message and a non-zero exit status instead of a
stack trace.

This is the Java implementation of Day 001. The Python and C versions solve the same
specification and print the same results.

## Features

- Four categories, 21 units, 29 friendly-name aliases (plus their plurals).
- One-shot conversion, unit listing, adjustable precision, and an interactive mode.
- Strict validation: non-numeric input, unknown units, mixed categories, non-finite values
  and temperatures below absolute zero are all rejected with a specific message.
- 178 checks in a dependency-free test suite, including a round-trip check for every pair of
  units in every category and end-to-end tests of the command line.

## Supported units

| Category    | Units                    | Base unit |
|-------------|--------------------------|-----------|
| length      | `mm` `cm` `m` `km` `in` `ft` `yd` `mi` | metre     |
| mass        | `mg` `g` `kg` `t` `oz` `lb`            | kilogram  |
| temperature | `k` `c` `f`                            | kelvin    |
| volume      | `ml` `l` `gal` `cup`                   | litre     |

Friendly names are accepted too: `kilometer`, `metre`, `inches`, `pounds`, `celsius`,
`fahrenheit`, `litres`, `gallons`, and the rest.

## How it works

Every unit is a record `Unit(symbol, category, factor, offset)` describing its relation to
the category's base unit:

```
base = value * factor + offset
```

That one formula covers plain scaling (`km → m` is `factor = 1000`) and the shifted
temperature scales (celsius to kelvin is `offset = 273.15`), so `convert()` has no
per-category branches beyond the absolute-zero check.

| Class | Responsibility |
|-------|----------------|
| `UnitConverter` | data (a `LinkedHashMap` registry and an alias `HashMap`), validation, pure conversion and formatting; never touches the console |
| `UnitConverter.Category` | the four categories, with a lowercase label used in messages |
| `UnitConverter.Unit` | immutable record holding one unit's symbol, category, factor and offset |
| `UnitConverter.ConversionException` | the single error type, an `IllegalArgumentException` so bad input is an unchecked failure |
| `Main` | argument parsing, printing, exit status, interactive loop |
| `UnitConverterTest` | test runner: a tiny harness instead of JUnit, so a bare JDK is enough |

`Main.run(String[], PrintStream, PrintStream, BufferedReader)` takes its streams as
parameters. That is what lets the tests drive the real CLI — output, error text and exit
code — without starting a process.

## Building and running

```bash
make build                              # javac -encoding UTF-8 -Xlint:all -d out src/*.java
java -cp out Main 10 km mi              # one-shot
java -cp out Main 2.5 kg lb -p 4        # four significant digits
java -cp out Main --list                # every category
java -cp out Main --list temperature    # one category
java -cp out Main                       # interactive mode
```

or, without `make`:

```bash
./run.sh 10 km mi
./test.sh
```

```
$ java -cp out Main 10 km mi
10 km = 6.21371 mi

$ java -cp out Main 2.5 kg lb -p 4
2.5 kg = 5.512 lb

$ java -cp out Main 100 c f
100 c = 212 f

$ java -cp out Main -40 c f
-40 c = -40 f

$ java -cp out Main --list
length: cm, ft, in, km, m, mi, mm, yd
mass: g, kg, lb, mg, oz, t
temperature: c, f, k
volume: cup, gal, l, ml
```

Interactive mode:

```
$ java -cp out Main
Unit converter - type e.g. '10 km mi', blank line or 'quit' to exit.
Type 'list' for the supported units.

> 2.5 kg lb
2.5 kg = 5.51156 lb
>
```

## Errors

| Input | Output | Exit |
|-------|--------|------|
| `java -cp out Main abc m km` | `Error: 'abc' is not a number.` | 2 |
| `java -cp out Main 5 kg km` | `Error: Cannot convert kg (mass) to km (length).` | 2 |
| `java -cp out Main -300 c k` | `Error: Temperature is below absolute zero.` | 2 |
| `java -cp out Main 1 parsec km` | `Error: Unknown unit 'parsec'. Known units: …` | 2 |
| `java -cp out Main 5 kg` | usage message | 2 |
| `java -cp out Main 1e999 m km` | `Error: Value must be a finite number.` | 2 |

## Tests

```bash
make test        # or ./test.sh
```

```
OK — 178/178 tests passed
```

The suite covers name normalization and aliases, numeric parsing (`NaN`, `Infinity`, `10d`,
`1e999` and digit separators are all rejected), every conversion direction, a full round
trip over all unit pairs, formatting and precision, and the CLI through `Main.run`.

It prints each failure and exits with status 1 when anything fails.

## Concepts practised

- A `record` as an immutable value type, and an `enum` that owns its display label.
- A `LinkedHashMap` registry for stable listing order plus a `HashMap` for aliases.
- Separating a pure core from I/O so the CLI is testable without a process.
- Taming `String.format("%g")`, which pads mantissas (`212.000`) where C and Python do not,
  so all three implementations print identically.
- Throwing a specific unchecked exception and letting `Main` turn it into an exit code.
- Writing a small assertion harness when a full test framework would be overkill.
