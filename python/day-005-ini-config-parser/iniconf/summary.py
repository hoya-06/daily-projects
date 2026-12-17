"""The deterministic summary of a merged configuration.

The summary answers "what did these files end up saying" without printing every
value:

* how many files were layered, and how many of their assignments replaced an
  earlier one;
* how many named sections and how many keys there are, split into the global
  section and the named ones;
* how many keys have each of the four types;
* the longest key path and the longest value, measured in code points, the
  first one in report order winning a tie;
* one line of key counts per section.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, Optional, Tuple

from .config import Config, type_counts

#: Code points shown in a preview before the ellipsis.
PREVIEW_LIMIT = 32

#: Appended to a preview that was cut.
ELLIPSIS = "…"


@dataclass(frozen=True)
class Summary:
    """Everything the summary report prints."""

    sources: Tuple[str, ...]
    section_count: int
    key_count: int
    global_key_count: int
    section_key_count: int
    type_counts: Dict[str, int]
    overrides: int
    longest_key: Optional[str]
    longest_key_length: Optional[int]
    longest_value: Optional[str]
    longest_value_length: Optional[int]
    sections: Tuple[Tuple[Optional[str], int], ...]


def key_path(section: str, key: str) -> str:
    """The full name of a key: ``section.key``, or just ``key`` when global."""
    return key if section == "" else f"{section}.{key}"


def summarize(config: Config) -> Summary:
    """Computes the summary of *config*."""
    pairs = config.keys()
    named = config.named_sections()

    longest_key: Optional[str] = None
    longest_key_length = -1
    longest_value: Optional[str] = None
    longest_value_length = -1
    global_key_count = 0

    for section_name, key in pairs:
        if section_name == "":
            global_key_count += 1

        path = key_path(section_name, key.name)
        if len(path) > longest_key_length:
            longest_key = path
            longest_key_length = len(path)

        text = key.value.text
        if len(text) > longest_value_length:
            longest_value = text
            longest_value_length = len(text)

    sections: Tuple[Tuple[Optional[str], int], ...] = tuple(
        (None if section.name == "" else section.name, len(section))
        for section in config.ordered_sections()
    )

    return Summary(
        sources=tuple(config.sources),
        section_count=len(named),
        key_count=len(pairs),
        global_key_count=global_key_count,
        section_key_count=len(pairs) - global_key_count,
        type_counts=type_counts(config),
        overrides=config.overrides,
        longest_key=longest_key,
        longest_key_length=None if longest_key is None else longest_key_length,
        longest_value=longest_value,
        longest_value_length=None if longest_value is None else longest_value_length,
        sections=sections,
    )


def preview(text: str) -> str:
    """The first :data:`PREVIEW_LIMIT` code points of *text*, cut with ``…``."""
    if len(text) <= PREVIEW_LIMIT:
        return text
    return text[:PREVIEW_LIMIT] + ELLIPSIS
