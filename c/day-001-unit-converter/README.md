# Day 001 — Unit converter (C)

A command-line unit converter for length, mass, temperature and volume. It accepts symbols
(`km`, `lb`, `c`) or plain names (`kilometers`, `pounds`, `celsius`), validates every input
before converting, and reports problems as a message and a non-zero exit status instead of a
crash or a stack trace.

This is the C implementation of Day 001. The Python and Java versions solve the same
specification and print the same results.

## Features

- Four categories, 21 units, 29 friendly-name aliases (plus their plurals).
- One-shot conversion, unit listing, adjustable precision, and an interactive mode.
- Strict validation: non-numeric input, unknown units, mixed categories, non-finite values
  and temperatures below absolute zero are all rejected with a specific message.
- 232 checks in a dependency-free test harness, including a round-trip check for every pair
  of units in every category.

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

Every unit is a `conv_unit` struct holding its symbol, category and its relation to the
category's base unit:

```
base = value * factor + offset
```

That one formula covers plain scaling (`km → m` is `factor = 1000`) and the shifted
temperature scales (celsius to kelvin is `offset = 273.15`), so the conversion path has no
per-category branches beyond the absolute-zero check.

| File | Responsibility |
|------|----------------|
| `converter.h` | public API: the unit struct, the `conv_status` result codes, one doc comment per function |
| `converter.c` | unit and alias tables, validation, pure conversion, formatting |
| `main.c` | argument parsing, printing, exit status, interactive loop |
| `test_converter.c` | test harness built from three macros, no external framework |
| `Makefile` | `all` / `test` / `run` / `clean` targets |

No function in `converter.c` prints anything. Results are written into caller-supplied
buffers and failures into an error buffer, which is what makes the core testable and keeps
console output in `main.c`. Every buffer write is length-checked, and truncation is reported
as `CONV_ERR_BUFFER` rather than silently producing a cut-off string.

```c
conv_status conv_convert(double value, const char *from_unit, const char *to_unit,
                         double *out, char *err, size_t err_len);
```

## Building and running

```bash
make                                    # builds ./converter
./converter 10 km mi                    # one-shot
./converter 2.5 kg lb -p 4              # four significant digits
./converter --list                      # every category
./converter --list temperature          # one category
./converter                            # interactive mode
make test                               # builds and runs ./test_converter
make clean                              # removes both binaries
```

or, without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o converter main.c converter.c -lm
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_converter test_converter.c converter.c -lm
```

```
$ ./converter 10 km mi
10 km = 6.21371 mi

$ ./converter 2.5 kg lb -p 4
2.5 kg = 5.512 lb

$ ./converter 100 c f
100 c = 212 f

$ ./converter -40 c f
-40 c = -40 f

$ ./converter --list
length: cm, ft, in, km, m, mi, mm, yd
mass: g, kg, lb, mg, oz, t
temperature: c, f, k
volume: cup, gal, l, ml
```

Interactive mode:

```
$ ./converter
Unit converter - type e.g. '10 km mi', blank line or 'quit' to exit.
Type 'list' for the supported units.

> 2.5 kg lb
2.5 kg = 5.51156 lb
>
```

## Errors

| Input | Output | Exit |
|-------|--------|------|
| `./converter abc m km` | `Error: 'abc' is not a number.` | 2 |
| `./converter 5 kg km` | `Error: Cannot convert kg (mass) to km (length).` | 2 |
| `./converter -300 c k` | `Error: Temperature is below absolute zero.` | 2 |
| `./converter 1 parsec km` | `Error: Unknown unit 'parsec'. Known units: …` | 2 |
| `./converter 5 kg` | usage message | 2 |
| `./converter 1e999 m km` | `Error: Value must be a finite number.` | 2 |

## Tests

```bash
make test
```

```
OK - 232/232 checks passed
```

The suite covers name normalization and aliases, numeric parsing (`inf`, `nan`, `10d`,
`0x10`, `1e999` and digit separators are all rejected), every conversion direction, a full
round trip over all unit pairs, formatting and precision, buffer truncation, and
`conv_convert_text` end to end. Failures print the file, line and expression, and the
program exits with status 1.

## Concepts practised

- Static, `const` tables as data, with lookup loops instead of branching logic.
- A header/source split: public API documented in `converter.h`, helpers `static` in the
  `.c` file.
- Bounded string handling with `snprintf`, explicit buffer sizes, and error reporting
  instead of silent truncation.
- Strict numeric parsing: a hand-written decimal validator in front of `strtod`, so `inf`,
  `nan`, `0x10` and `10d` never reach the converter.
- Enum status codes plus an error-message buffer, a pattern that scales to larger APIs.
- Testing without a framework, and building with `-Wall -Wextra -Wpedantic` kept warning-free.
