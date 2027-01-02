"""Executing a parsed script against an interval scheduler.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (duplicate interval, missing interval, weight
overflow) raises :class:`ScriptError` at the position of the failing
command, and the partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import SchedulerError, ScriptError
from .scheduler import IntervalScheduler
from .script import Op


@dataclass
class RunResult:
    """Everything a finished run reports."""

    operations: int
    adds: int
    removes: int
    sorts: int
    comparisons: int
    schedules: int
    weighteds: int
    merges: int
    interval_count: int
    peak_intervals: int
    last_schedule_count: Optional[int]
    last_weighted_value: Optional[int]
    output: str


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh scheduler and returns outputs and statistics."""
    scheduler = IntervalScheduler()
    lines: List[str] = []
    operations = 0
    peak_intervals = 0

    for op in ops:
        kind = op.kind
        args = op.args
        try:
            if kind == "add":
                scheduler.add(args[0], op.start, op.end, op.weight)
            elif kind == "remove":
                scheduler.remove(args[0])
            elif kind == "schedule":
                lines.append(scheduler.schedule())
            elif kind == "weighted":
                lines.append(scheduler.weighted())
            elif kind == "merge":
                lines.extend(scheduler.merge())
            elif kind == "dump":
                lines.extend(scheduler.dump_lines())
            elif kind == "clear":
                scheduler.clear()
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{kind}'.")
        except SchedulerError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if scheduler.interval_count > peak_intervals:
            peak_intervals = scheduler.interval_count

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        operations=operations,
        adds=scheduler.adds,
        removes=scheduler.removes,
        sorts=scheduler.sorts,
        comparisons=scheduler.comparisons,
        schedules=scheduler.schedules,
        weighteds=scheduler.weighteds,
        merges=scheduler.merges,
        interval_count=scheduler.interval_count,
        peak_intervals=peak_intervals,
        last_schedule_count=scheduler.last_schedule_count,
        last_weighted_value=scheduler.last_weighted_value,
        output=output,
    )
