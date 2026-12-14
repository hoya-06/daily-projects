"""Rendering an analysis as plain text or as JSON.

Both renderers are deterministic — same input and options, same bytes — which
is what lets the Python, Java and C versions be compared with ``diff``.
"""

from __future__ import annotations

from typing import List

from .analysis import Analysis

#: Width of the label column in the text report.
_LABEL_WIDTH = 12

#: Minimum width of the word column; longer words widen it.
_MIN_WORD_WIDTH = 20

#: Width of the count column.
_COUNT_WIDTH = 5

_ESCAPES = {
    '"': '\\"',
    "\\": "\\\\",
    "\b": "\\b",
    "\f": "\\f",
    "\n": "\\n",
    "\r": "\\r",
    "\t": "\\t",
}


def json_string(value: str) -> str:
    """Quote *value* as a JSON string, leaving non-ASCII text readable."""
    parts: List[str] = ['"']
    for ch in value:
        escape = _ESCAPES.get(ch)
        if escape is not None:
            parts.append(escape)
        elif ch < " " or ch == "\x7f":
            parts.append(f"\\u{ord(ch):04x}")
        else:
            parts.append(ch)
    parts.append('"')
    return "".join(parts)


def _label_row(label: str, value: int) -> str:
    return f"{label:<{_LABEL_WIDTH}}{value}"


def render_text(analysis: Analysis) -> str:
    """The human-readable report, ending with a newline."""
    metrics = analysis.metrics
    shown = analysis.shown

    lines = [
        _label_row("lines", metrics.lines),
        _label_row("words", metrics.words),
        _label_row("characters", metrics.characters),
        _label_row("bytes", metrics.bytes),
        _label_row("sentences", metrics.sentences),
        f"top {len(shown)} words of {analysis.distinct} distinct ({analysis.mode}):",
    ]

    width = max([_MIN_WORD_WIDTH] + [len(item.word) for item in shown])
    for rank, item in enumerate(shown, start=1):
        padding = " " * (width - len(item.word))
        lines.append(f"  {rank}. {item.word}{padding}{item.count:>{_COUNT_WIDTH}}")

    return "\n".join(lines) + "\n"


def render_json(analysis: Analysis) -> str:
    """The same report as a JSON object, ending with a newline."""
    metrics = analysis.metrics
    shown = analysis.shown

    lines = [
        "{",
        f'  "input": {json_string(analysis.source)},',
        f'  "lines": {metrics.lines},',
        f'  "words": {metrics.words},',
        f'  "characters": {metrics.characters},',
        f'  "bytes": {metrics.bytes},',
        f'  "sentences": {metrics.sentences},',
        f'  "distinctWords": {analysis.distinct},',
        f'  "top": {analysis.top},',
        f'  "ignoreCase": {"true" if analysis.ignore_case else "false"},',
    ]

    if shown:
        lines.append('  "wordFrequencies": [')
        for index, item in enumerate(shown):
            comma = "," if index + 1 < len(shown) else ""
            lines.append(
                f'    {{"word": {json_string(item.word)}, "count": {item.count}}}{comma}'
            )
        lines.append("  ]")
    else:
        lines.append('  "wordFrequencies": []')

    lines.append("}")
    return "\n".join(lines) + "\n"
