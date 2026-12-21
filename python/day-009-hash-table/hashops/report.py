"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 14 columns followed
  by two spaces. Slots that do not apply to a strategy print ``-`` (``maxProbe``
  and ``tombstones`` for chaining; ``maxChain`` for probing).
* **JSON**: a pretty-printed object with the same numbers. The inapplicable
  slots are ``null``, ``loadFactor`` is a number with three decimals
  (rendered from integer thousandths, never a float), and the ``entries``
  array holds one-line objects sorted by key in code-point order. Non-ASCII
  text stays readable; only JSON's mandatory escapes are used.
"""

from __future__ import annotations

from typing import List

from .engine import RunResult, format_entries, format_load_factor

#: Width of the key column in the stats report.
KEY_WIDTH = 14


def json_quote(text: str) -> str:
    """Quotes ``text`` as a JSON string, keeping non-ASCII text readable."""
    out = ['"']
    for char in text:
        if char == '"':
            out.append('\\"')
        elif char == "\\":
            out.append("\\\\")
        elif char == "\n":
            out.append("\\n")
        elif char == "\r":
            out.append("\\r")
        elif char == "\t":
            out.append("\\t")
        elif char == "\b":
            out.append("\\b")
        elif char == "\f":
            out.append("\\f")
        elif ord(char) < 0x20:
            out.append(f"\\u{ord(char):04x}")
        else:
            out.append(char)
    out.append('"')
    return "".join(out)


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows = [
        ("strategy", result.strategy),
        ("capacity", str(result.capacity)),
        ("size", str(result.size)),
        ("peakSize", str(result.peak_size)),
        ("loadFactor", format_load_factor(result.load_thousandths)),
        ("operations", str(result.operations)),
        ("puts", str(result.puts)),
        ("overwrites", str(result.overwrites)),
        ("deletes", str(result.deletes)),
        ("lookups", str(result.lookups)),
        ("resizes", str(result.resizes)),
        ("collisions", str(result.collisions)),
        ("probes", str(result.probes)),
        ("maxChain", "-" if result.max_chain is None else str(result.max_chain)),
        ("maxProbe", "-" if result.max_probe is None else str(result.max_probe)),
        ("tombstones", "-" if result.tombstones is None else str(result.tombstones)),
        ("bucketsUsed", str(result.buckets_used)),
        ("entries", format_entries(result.entries)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "strategy": {json_quote(result.strategy)},')
    lines.append(f'  "capacity": {result.capacity},')
    lines.append(f'  "size": {result.size},')
    lines.append(f'  "peakSize": {result.peak_size},')
    lines.append(
        f'  "loadFactor": {format_load_factor(result.load_thousandths)},'
    )
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "puts": {result.puts},')
    lines.append(f'  "overwrites": {result.overwrites},')
    lines.append(f'  "deletes": {result.deletes},')
    lines.append(f'  "lookups": {result.lookups},')
    lines.append(f'  "resizes": {result.resizes},')
    lines.append(f'  "collisions": {result.collisions},')
    lines.append(f'  "probes": {result.probes},')
    lines.append(
        '  "maxChain": '
        + ("null" if result.max_chain is None else str(result.max_chain))
        + ","
    )
    lines.append(
        '  "maxProbe": '
        + ("null" if result.max_probe is None else str(result.max_probe))
        + ","
    )
    lines.append(
        '  "tombstones": '
        + ("null" if result.tombstones is None else str(result.tombstones))
        + ","
    )
    lines.append(f'  "bucketsUsed": {result.buckets_used},')
    if not result.entries:
        lines.append('  "entries": []')
    else:
        lines.append('  "entries": [')
        for index, (key, value) in enumerate(result.entries):
            comma = "," if index + 1 < len(result.entries) else ""
            lines.append(
                f"    {{\"key\": {json_quote(key)}, \"value\": {json_quote(value)}}}{comma}"
            )
        lines.append("  ]")
    lines.append("}")
    return "\n".join(lines) + "\n"
