"""Executing a parsed script against a trie.

The whole script is parsed before a single operation runs, so a syntax error
anywhere wins over an earlier runtime failure. Execution then walks the
operations in order, collecting the lines that output-producing commands
print. A runtime failure (missing word, no prefix match) raises
:class:`ScriptError` at the position of the failing command, and the partial
output is never printed.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Sequence

from .errors import ScriptError, TrieError
from .script import Op
from .trie import Trie


@dataclass
class RunResult:
    """Everything a finished run reports."""

    size: int
    peak_size: int
    nodes: int
    peak_nodes: int
    height: int
    operations: int
    inserts: int
    duplicates: int
    deletes: int
    pruned_nodes: int
    lookups: int
    builds: int
    chars_visited: int
    words: List[str]
    output: str


def format_words(words: Sequence[str]) -> str:
    """Formats words as ``[w1, w2]`` (``[]`` when empty)."""
    return "[" + ", ".join(words) + "]"


def execute(ops: Sequence[Op]) -> RunResult:
    """Runs *ops* on a fresh trie and returns its outputs and statistics."""
    trie = Trie()
    lines: List[str] = []
    operations = 0
    peak_size = 0
    peak_nodes = 1  # the root exists from the start

    for op in ops:
        try:
            if op.kind == "insert":
                trie.insert(op.word or "")
            elif op.kind == "contains":
                lines.append("true" if trie.contains(op.word or "") else "false")
            elif op.kind == "startsWith":
                lines.append("true" if trie.starts_with(op.word or "") else "false")
            elif op.kind == "count":
                lines.append(str(trie.count(op.word or "")))
            elif op.kind == "delete":
                trie.delete(op.word or "")
            elif op.kind == "keys":
                lines.append(format_words(trie.keys(op.word or "")))
            elif op.kind == "longestPrefix":
                lines.append(trie.longest_prefix(op.word or ""))
            elif op.kind == "build":
                trie.build(op.words)
            elif op.kind == "size":
                lines.append(str(trie.size))
            elif op.kind == "nodes":
                lines.append(str(trie.nodes))
            elif op.kind == "height":
                lines.append(str(trie.height()))
            elif op.kind == "empty":
                lines.append("true" if trie.size == 0 else "false")
            elif op.kind == "clear":
                trie.clear()
            elif op.kind == "dump":
                lines.extend(trie.dump_lines())
            else:  # pragma: no cover - the parser only makes known ops
                raise ScriptError(op.line, op.column, f"unknown command '{op.kind}'.")
        except TrieError as exc:
            raise ScriptError(op.line, op.column, str(exc)) from exc

        operations += 1
        if trie.size > peak_size:
            peak_size = trie.size
        if trie.nodes > peak_nodes:
            peak_nodes = trie.nodes

    output = "".join(line + "\n" for line in lines)
    return RunResult(
        size=trie.size,
        peak_size=peak_size,
        nodes=trie.nodes,
        peak_nodes=peak_nodes,
        height=trie.height(),
        operations=operations,
        inserts=trie.inserts,
        duplicates=trie.duplicates,
        deletes=trie.deletes,
        pruned_nodes=trie.pruned_nodes,
        lookups=trie.lookups,
        builds=trie.builds,
        chars_visited=trie.chars_visited,
        words=trie.all_words(),
        output=output,
    )
