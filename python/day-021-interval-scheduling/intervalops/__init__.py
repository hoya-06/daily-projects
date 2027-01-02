"""Day 021 — greedy interval scheduling & activity selection (Python).

A small package that reads an operation script, parses it strictly and runs
it against an interval catalog built entirely from scratch: half-open
intervals ``[start, end)`` with unique names, non-negative int64 endpoints
and weights; a hand-written stable bottom-up iterative merge sort with key
comparison counting; greedy earliest-finish activity selection; weighted
interval scheduling by bottom-up DP with binary search and a prefer-skip
backtrack; overlapping/touching interval merging; and deterministic counters.

Run with ``python3 -m intervalops [--stats | --json] [FILE]``.
"""

from .engine import RunResult, execute
from .errors import InputError, SchedulerError, ScriptError, UsageError
from .scheduler import (
    DEFAULT_WEIGHT,
    MAX_VALUE,
    Interval,
    IntervalScheduler,
    merge_sort,
)
from .script import DEFAULT_WEIGHT as DEFAULT_ADD_WEIGHT
from .script import MAX_VALUE as MAX_PARSE_VALUE

__all__ = [
    "DEFAULT_ADD_WEIGHT",
    "DEFAULT_WEIGHT",
    "Interval",
    "IntervalScheduler",
    "InputError",
    "MAX_PARSE_VALUE",
    "MAX_VALUE",
    "RunResult",
    "SchedulerError",
    "ScriptError",
    "UsageError",
    "execute",
    "merge_sort",
]
