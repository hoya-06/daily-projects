#!/usr/bin/env python3
"""Day 1 — a small, well-behaved unit converter.

The program converts a number between units of the same category (length,
mass, temperature, volume) either straight from the command line or in a
small interactive loop.

Design notes
------------
* Every unit is described by the linear relation to its category's base unit:
      base = value * factor + offset
  which covers plain scaling (length, mass, volume) and the shifted
  temperature scales without special-casing them in the conversion path.
* All user-facing input goes through the same validation, so the CLI and the
  functions behave identically and can be tested directly.
"""

from __future__ import annotations

import argparse
import math
import re
import sys
from typing import Dict, List, Tuple

# unit -> (factor, offset); base = value * factor + offset
_UNITS: Dict[str, Dict[str, Tuple[float, float]]] = {
    "length": {
        "mm": (0.001, 0.0),
        "cm": (0.01, 0.0),
        "m": (1.0, 0.0),
        "km": (1000.0, 0.0),
        "in": (0.0254, 0.0),
        "ft": (0.3048, 0.0),
        "yd": (0.9144, 0.0),
        "mi": (1609.344, 0.0),
    },
    "mass": {
        "mg": (1e-6, 0.0),
        "g": (1e-3, 0.0),
        "kg": (1.0, 0.0),
        "t": (1000.0, 0.0),
        "oz": (0.028349523125, 0.0),
        "lb": (0.45359237, 0.0),
    },
    # base unit of temperature is the kelvin
    "temperature": {
        "k": (1.0, 0.0),
        "c": (1.0, 273.15),
        "f": (5.0 / 9.0, 255.37222222222223),
    },
    "volume": {
        "ml": (0.001, 0.0),
        "l": (1.0, 0.0),
        "gal": (3.785411784, 0.0),
        "cup": (0.2365882365, 0.0),
    },
}

# Friendly spellings the user may type instead of the short symbol.
_ALIASES: Dict[str, str] = {
    "millimeter": "mm",
    "millimetre": "mm",
    "centimeter": "cm",
    "centimetre": "cm",
    "meter": "m",
    "metre": "m",
    "kilometer": "km",
    "kilometre": "km",
    "inch": "in",
    "foot": "ft",
    "feet": "ft",
    "yard": "yd",
    "mile": "mi",
    "milligram": "mg",
    "gram": "g",
    "kilogram": "kg",
    "tonne": "t",
    "ton": "t",
    "ounce": "oz",
    "pound": "lb",
    "kelvin": "k",
    "celsius": "c",
    "centigrade": "c",
    "fahrenheit": "f",
    "milliliter": "ml",
    "millilitre": "ml",
    "liter": "l",
    "litre": "l",
    "gallon": "gal",
}


class ConversionError(ValueError):
    """Raised when a conversion request cannot be carried out."""


def normalize_unit(name: str) -> str:
    """Return the canonical unit symbol for *name* (case and spacing free)."""
    if not isinstance(name, str):
        raise ConversionError(f"Unit must be text, got {type(name).__name__}.")
    key = name.strip().lower()
    if not key:
        raise ConversionError("Unit name is empty.")
    if key in _ALIASES:
        return _ALIASES[key]
    # accept plurals of the friendly names: "kilometers" -> "kilometer.json"
    if key.endswith("s") and key[:-1] in _ALIASES:
        return _ALIASES[key[:-1]]
    return key


# A plain decimal number, optionally in scientific notation. Stricter than
# float(), which also accepts "inf", "nan" and "1_000" — none of which a
# converter should take from a user.
_NUMBER = re.compile(r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?\Z")


def parse_value(raw: str) -> float:
    """Parse a decimal number from text, rejecting anything non-finite."""
    if not isinstance(raw, str):
        raise ConversionError("Value must be given as text.")
    text = raw.strip()
    if not text:
        raise ConversionError("Value is empty.")
    if not _NUMBER.match(text):
        raise ConversionError(f"'{raw}' is not a number.")
    value = float(text)
    if not math.isfinite(value):
        raise ConversionError("Value must be a finite number.")
    return value


def category_of(unit: str) -> str:
    """Return the category a canonical unit symbol belongs to."""
    symbol = normalize_unit(unit)
    for category, table in _UNITS.items():
        if symbol in table:
            return category
    known = ", ".join(sorted(s for table in _UNITS.values() for s in table))
    raise ConversionError(f"Unknown unit '{unit}'. Known units: {known}.")


def units_in(category: str) -> List[str]:
    """Return the unit symbols of *category* in a stable order."""
    key = category.strip().lower()
    if key not in _UNITS:
        raise ConversionError(
            f"Unknown category '{category}'. Known categories: {', '.join(_UNITS)}."
        )
    return sorted(_UNITS[key])


def convert(value: float, from_unit: str, to_unit: str) -> float:
    """Convert *value* from one unit to another of the same category.

    Raises ConversionError for unknown units, mixed categories, non-finite
    values, or a temperature result below absolute zero.
    """
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ConversionError("Value must be a number.")
    value = float(value)
    if not math.isfinite(value):
        raise ConversionError("Value must be a finite number.")

    from_symbol = normalize_unit(from_unit)
    to_symbol = normalize_unit(to_unit)
    from_category = category_of(from_symbol)
    to_category = category_of(to_symbol)
    if from_category != to_category:
        raise ConversionError(
            f"Cannot convert {from_symbol} ({from_category}) "
            f"to {to_symbol} ({to_category})."
        )

    from_factor, from_offset = _UNITS[from_category][from_symbol]
    to_factor, to_offset = _UNITS[to_category][to_symbol]

    base = value * from_factor + from_offset
    if from_category == "temperature" and base < 0.0:
        raise ConversionError("Temperature is below absolute zero.")

    return (base - to_offset) / to_factor


def format_value(value: float, precision: int = 6) -> str:
    """Format a number with *precision* significant digits, without -0."""
    if precision < 1:
        raise ConversionError("Precision must be at least 1.")
    text = f"{value:.{precision}g}"
    return "0" if text in {"-0", "-0.0"} else text


def convert_text(raw_value: str, from_unit: str, to_unit: str, precision: int = 6) -> str:
    """Validate, convert and format in one step; returns e.g. '10 km = 6.21371 mi'."""
    value = parse_value(raw_value)
    result = convert(value, from_unit, to_unit)
    from_symbol = normalize_unit(from_unit)
    to_symbol = normalize_unit(to_unit)
    return (
        f"{format_value(value, precision)} {from_symbol} = "
        f"{format_value(result, precision)} {to_symbol}"
    )


def _run_interactive() -> int:
    """Read 'value from to' lines from stdin until the user quits."""
    print("Unit converter - type e.g. '10 km mi', blank line or 'quit' to exit.")
    print("Type 'list' for the supported units.\n")
    while True:
        try:
            line = input("> ").strip()
        except EOFError:
            print()
            return 0
        if not line or line.lower() in {"quit", "exit", "q"}:
            return 0
        if line.lower() == "list":
            _print_units()
            continue
        parts = line.split()
        if len(parts) != 3:
            print("Expected: <value> <from_unit> <to_unit>", file=sys.stderr)
            continue
        try:
            print(convert_text(*parts))
        except ConversionError as exc:
            print(f"Error: {exc}", file=sys.stderr)


def _print_units() -> None:
    for category in _UNITS:
        print(f"{category}: {', '.join(units_in(category))}")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="converter",
        description="Convert between units of length, mass, temperature and volume.",
        epilog="Example: python3 converter.py 100 c f",
    )
    parser.add_argument("value", nargs="?", help="number to convert")
    parser.add_argument("from_unit", nargs="?", help="unit of the value")
    parser.add_argument("to_unit", nargs="?", help="unit to convert to")
    parser.add_argument(
        "--list",
        metavar="CATEGORY",
        nargs="?",
        const="all",
        help="list supported units, optionally for one category",
    )
    parser.add_argument(
        "-p",
        "--precision",
        type=int,
        default=6,
        metavar="N",
        help="significant digits to print (default: 6)",
    )
    return parser


def main(argv: List[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.list is not None:
        try:
            if args.list == "all":
                _print_units()
            else:
                print(f"{args.list.lower()}: {', '.join(units_in(args.list))}")
        except ConversionError as exc:
            print(f"Error: {exc}", file=sys.stderr)
            return 2
        return 0

    if args.value is None:
        if args.from_unit or args.to_unit:
            parser.error("give a value, a from-unit and a to-unit together")
        return _run_interactive()

    if args.from_unit is None or args.to_unit is None:
        parser.error("both the from-unit and the to-unit are required")

    try:
        print(convert_text(args.value, args.from_unit, args.to_unit, args.precision))
    except ConversionError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
