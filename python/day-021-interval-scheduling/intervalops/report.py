"""Rendering the two statistical reports byte for byte.

* **stats**: ``key  value`` rows whose keys are padded to 20 columns followed
  by two spaces. ``lastScheduleCount`` and ``lastWeightedValue`` show ``-``
  until their command has completed (and after any ``add``, ``remove`` or
  ``clear``).
* **JSON**: a pretty-printed object with the same fields; an absent last
  result is ``null``.
"""

from __future__ import annotations

from typing import List, Optional, Tuple

from .engine import RunResult

#: Width of the key column in the stats report.
KEY_WIDTH = 20


def _optional(value: Optional[int]) -> str:
    return "-" if value is None else str(value)


def _optional_json(value: Optional[int]) -> str:
    return "null" if value is None else str(value)


def render_stats(result: RunResult) -> str:
    """Renders the human-readable summary printed by ``--stats``."""
    rows: List[Tuple[str, str]] = [
        ("operations", str(result.operations)),
        ("adds", str(result.adds)),
        ("removes", str(result.removes)),
        ("sorts", str(result.sorts)),
        ("comparisons", str(result.comparisons)),
        ("schedules", str(result.schedules)),
        ("weighteds", str(result.weighteds)),
        ("merges", str(result.merges)),
        ("intervalCount", str(result.interval_count)),
        ("peakIntervals", str(result.peak_intervals)),
        ("lastScheduleCount", _optional(result.last_schedule_count)),
        ("lastWeightedValue", _optional(result.last_weighted_value)),
    ]
    return "".join(f"{key:<{KEY_WIDTH}}  {value}\n" for key, value in rows)


def render_json(result: RunResult) -> str:
    """Renders the ``--json`` report, ending with a newline."""
    lines: List[str] = ["{"]
    lines.append(f'  "operations": {result.operations},')
    lines.append(f'  "adds": {result.adds},')
    lines.append(f'  "removes": {result.removes},')
    lines.append(f'  "sorts": {result.sorts},')
    lines.append(f'  "comparisons": {result.comparisons},')
    lines.append(f'  "schedules": {result.schedules},')
    lines.append(f'  "weighteds": {result.weighteds},')
    lines.append(f'  "merges": {result.merges},')
    lines.append(f'  "intervalCount": {result.interval_count},')
    lines.append(f'  "peakIntervals": {result.peak_intervals},')
    lines.append(
        f'  "lastScheduleCount": {_optional_json(result.last_schedule_count)},'
    )
    lines.append(
        f'  "lastWeightedValue": {_optional_json(result.last_weighted_value)}'
    )
    lines.append("}")
    return "\n".join(lines) + "\n"
