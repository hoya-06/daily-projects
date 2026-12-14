"""One analysis result: the metrics, the ranked words and the options used."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Tuple

from .counters import TextMetrics, measure, tokenize
from .frequency import WordFrequency, count_frequencies


@dataclass(frozen=True)
class Analysis:
    """Everything the report needs, computed once."""

    source: str
    metrics: TextMetrics
    frequencies: Tuple[WordFrequency, ...]
    top: int
    ignore_case: bool

    @property
    def distinct(self) -> int:
        """How many different words the input contains."""
        return len(self.frequencies)

    @property
    def shown(self) -> Tuple[WordFrequency, ...]:
        """The entries the report lists: the best *top* of them."""
        return self.frequencies[: self.top]

    @property
    def mode(self) -> str:
        """``case-sensitive`` or ``case-insensitive``, as printed in the report."""
        return "case-insensitive" if self.ignore_case else "case-sensitive"


def analyze(
    source: str,
    text: str,
    top: int = 10,
    ignore_case: bool = False,
) -> Analysis:
    """Measure *text* and rank its words in one pass over the tokens."""
    if top < 1:
        raise ValueError("top must be at least 1")

    tokens = tokenize(text)
    return Analysis(
        source=source,
        metrics=measure(text, tokens),
        frequencies=tuple(count_frequencies(tokens, ignore_case)),
        top=top,
        ignore_case=ignore_case,
    )
