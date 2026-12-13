# Day 001 — Unit converter (Python)

A command-line unit converter for length, mass, temperature and volume. It accepts symbols
(`km`, `lb`, `c`) or plain names (`kilometers`, `pounds`, `celsius`), validates every input
before converting, and reports problems as a message and a non-zero exit status instead of a
traceback.

This is the Python implementation of Day 001. The Java and C versions solve the same
specification and print the same results.

## Features

- Four categories, 21 units, 29 friendly-name aliases (plus their plurals).
- One-shot conversion, unit listing, adjustable precision, and an interactive mode.
- Strict validation: non-numeric input, unknown units, mixed categories, non-finite values
  and temperatures below absolute zero are all rejected with a specific message.
- 35 unit tests, including a round-trip check for every pair of units in every category.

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

Every unit is a pair `(factor, offset)` describing its relation to the category's base unit:

```
base = value * factor + offset
```

That one formula covers plain scaling (`km → m` is `factor = 1000`) and the shifted
temperature scales (celsius to kelvin is `offset = 273.15`), so `convert()` has no
per-category branches beyond the absolute-zero check.

Layers:

| Part | Responsibility |
|------|----------------|
| `_UNITS`, `_ALIASES` | data: what each unit means, how names map to symbols |
| `normalize_unit`, `parse_value`, `category_of` | validation: turn user text into checked values |
| `convert`, `format_value`, `convert_text` | pure conversion and formatting |
| `build_parser`, `main`, `_run_interactive` | argument parsing, output, exit status |

`ConversionError` (a `ValueError` subclass) is the only error type the program raises, so
the CLI can catch user mistakes in one place.

## Running

```bash
python3 converter.py 10 km mi            # one-shot
python3 converter.py 2.5 kg lb -p 4      # four significant digits
python3 converter.py --list              # every category
python3 converter.py --list temperature  # one category
python3 converter.py                     # interactive mode
```

```
$ python3 converter.py 10 km mi
10 km = 6.21371 mi

$ python3 converter.py 2.5 kg lb -p 4
2.5 kg = 5.512 lb

$ python3 converter.py 100 c f
100 c = 212 f

$ python3 converter.py -40 c f
-40 c = -40 f

$ python3 converter.py --list
length: cm, ft, in, km, m, mi, mm, yd
mass: g, kg, lb, mg, oz, t
temperature: c, f, k
volume: cup, gal, l, ml
```

Interactive mode:

```
$ python3 converter.py
Unit converter - type e.g. '10 km mi', blank line or 'quit' to exit.
Type 'list' for the supported units.

> 2.5 kg lb
2.5 kg = 5.51156 lb
>
```

## Errors

| Input | Output | Exit |
|-------|--------|------|
| `abc m km` | `Error: 'abc' is not a number.` | 2 |
| `5 kg km` | `Error: Cannot convert kg (mass) to km (length).` | 2 |
| `-300 c k` | `Error: Temperature is below absolute zero.` | 2 |
| `1 parsec km` | `Error: Unknown unit 'parsec'. Known units: …` | 2 |
| `5 kg` | usage message from `argparse` | 2 |
| `inf m km` | `Error: 'inf' is not a number.` | 2 |
| `1e999 m km` | `Error: Value must be a finite number.` | 2 |

## Tests

```bash
python3 -m unittest -v
```

```
Ran 35 tests in 0.002s

OK
```

The suite covers name normalization and aliases, numeric parsing, every conversion
direction, a full round trip over all unit pairs, formatting and precision, and the CLI
itself by calling `main()` with captured stdout/stderr.

## Concepts practised

- Dictionaries as lookup tables instead of long `if/elif` chains.
- A single linear model (`factor`, `offset`) that removes special cases.
- Failing with a typed exception and a human-readable message.
- `argparse` with optional positionals (`nargs="?"`), `const` defaults, and a custom
  `epilog`.
- `%g` formatting for significant digits, including the negative-zero edge case.
- Testing a CLI without launching a subprocess.
