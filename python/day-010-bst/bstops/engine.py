"""Executing a parsed script against a binary search tree.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (a missing key, an empty tree, no predecessor or
successor) raises :class:`ScriptError` at the position of the failing
command, and the partial output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

from .errors import ScriptError, TreeError
from .script import Op
from .tree import make_tree


@dataclass
class RunResult:
    """Everything a finished run reports."""

    variant: str
    nodes: int
    peak_nodes: int
    height: int
    leaves: int
    operations: int
    inserts: int
    overwrites: int
    deletes: int
    deletes_leaf: int
    deletes_one_child: int
    deletes_two_children: int
    lookups: int
    comparisons: int
    rotations: Optional[int]
    ll: Optional[int]
    rr: Optional[int]
    lr: Optional[int]
    rl: Optional[int]
    keys: List[str]
    output: str


def format_keys(keys: Sequence[str]) -> str:
    """Formats keys as ``[a, b, c]`` (``[]`` when empty)."""
    return "[" + ", ".join(keys) + "]"


def execute(ops: Sequence[Op], variant: str = "plain") -> RunResult:
    """Runs *ops* on a fresh tree and returns its outputs and statistics."""
    tree = make_tree(variant)
    lines: List[str] = []
    operations = 0
    inserts = 0
    overwrites = 0
    lookups = 0
    peak_nodes = 0

    for op in ops:
        try:
            if op.kind == "insert":
                replaced = tree.insert(op.key or "", op.value or "")
                inserts += 1
                if replaced:
                    overwrites += 1
            elif op.kind == "search":
                lines.append(tree.search(op.key or ""))
                lookups += 1
            elif op.kind == "contains":
                lines.append("true" if tree.contains(op.key or "") else "false")
                lookups += 1
            elif op.kind == "delete":
                tree.delete(op.key or "")
            elif op.kind == "min":
                lines.append(tree.min_key())
            elif op.kind == "max":
                lines.append(tree.max_key())
            elif op.kind == "predecessor":
                lines.append(tree.predecessor(op.key or ""))
            elif op.kind == "successor":
                lines.append(tree.successor(op.key or ""))
            elif op.kind == "height":
                lines.append(str(tree.height))
            elif op.kind == "size":
                lines.append(str(tree.size))
            elif op.kind == "empty":
                lines.append("true" if tree.size == 0 else "false")
            elif op.kind == "clear":
                tree.clear()
            elif op.kind == "traversal":
                lines.append(format_keys(tree.traverse(op.key or "")))
            elif op.kind == "between":
                lines.append(format_keys(tree.between(op.key or "", op.value or "")))
            elif op.kind == "dump":
                lines.extend(tree.dump_lines())
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{op.kind}'.")
        except TreeError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if tree.size > peak_nodes:
            peak_nodes = tree.size

    output = "".join(line + "\n" for line in lines)
    balanced = tree.is_balanced
    return RunResult(
        variant=tree.variant_name,
        nodes=tree.size,
        peak_nodes=peak_nodes,
        height=tree.height,
        leaves=tree.leaves(),
        operations=operations,
        inserts=inserts,
        overwrites=overwrites,
        deletes=tree.deletes,
        deletes_leaf=tree.deletes_leaf,
        deletes_one_child=tree.deletes_one_child,
        deletes_two_children=tree.deletes_two_children,
        lookups=lookups,
        comparisons=tree.comparisons,
        rotations=tree.rotations if balanced else None,
        ll=tree.ll if balanced else None,
        rr=tree.rr if balanced else None,
        lr=tree.lr if balanced else None,
        rl=tree.rl if balanced else None,
        keys=tree.keys(),
        output=output,
    )
