"""Word frequency counting and ranking.

Ranking is fully determined, which is what makes the output comparable across
the three language versions:

1. higher count first;
2. equal counts are ordered by the word itself, compared by Unicode code point.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, List, Sequence


@dataclass(frozen=True)
class WordFrequency:
    """One word and how often it occurs."""

    word: str
    count: int


def case_fold(word: str) -> str:
    """Lower-case *word* for case-insensitive counting."""
    return word.lower()


def count_frequencies(
    tokens: Sequence[str], ignore_case: bool = False
) -> List[WordFrequency]:
    """Count *tokens* and return every distinct word, best ranked first."""
    counts: Dict[str, int] = {}
    for token in tokens:
        key = case_fold(token) if ignore_case else token
        counts[key] = counts.get(key, 0) + 1

    ordered = sorted(counts.items(), key=lambda item: (-item[1], item[0]))
    return [WordFrequency(word=word, count=count) for word, count in ordered]


def limit(frequencies: Sequence[WordFrequency], top: int) -> List[WordFrequency]:
    """The first *top* entries of an already ranked list."""
    return list(frequencies[:top])
