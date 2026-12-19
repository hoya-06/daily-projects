"""Grouping an edit script into unified-diff hunks and counting changes.

A hunk is a window of the edit script around one or more changes. Every
change gets ``--context N`` unchanged lines on each side; when two such
windows overlap or touch (at most ``2N`` unchanged lines between the changes)
they merge into one hunk, exactly as GNU diff does. When ``N`` is 0 the
windows have no context and only adjacent changes merge.

Hunk headers follow the unified diff format:

    @@ -oldStart,oldCount +newStart,newCount @@

Both counts are always printed, even when they are 1. When a count is 0 the
start is the number of lines consumed before the hunk — for example
``@@ -0,0 +1,3 @@`` inserting into an empty old file.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Tuple

from .lcs import DELETE, EQUAL, INSERT, Op
from .reader import TextFile


@dataclass(frozen=True)
class Hunk:
    """One unified-diff hunk: its header numbers, counts and script range."""

    old_start: int
    old_count: int
    new_start: int
    new_count: int
    added: int
    removed: int
    range_start: int
    range_end: int

    def header(self) -> str:
        """The ``@@ -a,b +c,d @@`` header line."""
        return (
            f"@@ -{self.old_start},{self.old_count} "
            f"+{self.new_start},{self.new_count} @@"
        )


@dataclass(frozen=True)
class DiffSummary:
    """Everything the text, stats and JSON reports need about one comparison."""

    old_name: str
    new_name: str
    identical: bool
    context: int
    old_lines: int
    new_lines: int
    added: int
    removed: int
    unchanged: int
    hunks: List[Hunk]


def _hunk_ranges(ops: List[Op], context: int) -> List[Tuple[int, int]]:
    """Returns the half-open script ranges of the hunks, in order."""
    changes = [index for index, op in enumerate(ops) if op.kind != EQUAL]
    if not changes:
        return []

    length = len(ops)
    ranges: List[Tuple[int, int]] = []
    start = max(0, changes[0] - context)
    end = min(length, changes[0] + context + 1)
    for change in changes[1:]:
        next_start = max(0, change - context)
        next_end = min(length, change + context + 1)
        if next_start <= end:
            if next_end > end:
                end = next_end
        else:
            ranges.append((start, end))
            start, end = next_start, next_end
    ranges.append((start, end))
    return ranges


def build_summary(
    old: TextFile, new: TextFile, ops: List[Op], context: int
) -> DiffSummary:
    """Counts the script's operations and groups its changes into hunks."""
    added = 0
    removed = 0
    unchanged = 0
    for op in ops:
        if op.kind == INSERT:
            added += 1
        elif op.kind == DELETE:
            removed += 1
        else:
            unchanged += 1

    hunks: List[Hunk] = []
    old_before = 0
    new_before = 0
    position = 0
    for start, end in _hunk_ranges(ops, context):
        while position < start:
            if ops[position].kind != INSERT:
                old_before += 1
            if ops[position].kind != DELETE:
                new_before += 1
            position += 1

        old_count = 0
        new_count = 0
        hunk_added = 0
        hunk_removed = 0
        for index in range(start, end):
            kind = ops[index].kind
            if kind == EQUAL:
                old_count += 1
                new_count += 1
            elif kind == DELETE:
                old_count += 1
                hunk_removed += 1
            else:
                new_count += 1
                hunk_added += 1

        old_start = old_before + 1 if old_count > 0 else old_before
        new_start = new_before + 1 if new_count > 0 else new_before
        hunks.append(
            Hunk(
                old_start=old_start,
                old_count=old_count,
                new_start=new_start,
                new_count=new_count,
                added=hunk_added,
                removed=hunk_removed,
                range_start=start,
                range_end=end,
            )
        )
        old_before += old_count
        new_before += new_count
        position = end

    return DiffSummary(
        old_name=old.name,
        new_name=new.name,
        identical=added == 0 and removed == 0,
        context=context,
        old_lines=len(old.lines),
        new_lines=len(new.lines),
        added=added,
        removed=removed,
        unchanged=unchanged,
        hunks=hunks,
    )
