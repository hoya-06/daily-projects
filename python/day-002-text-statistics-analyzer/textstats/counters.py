"""Counting primitives for the text statistics analyser.

The rules below are the specification the Java and C versions implement as
well, so every definition is spelled out instead of being inherited from a
library function that could drift between releases:

* **Line** — text ends a line at ``\\n``. A trailing ``\\n`` does not open an
  extra empty line, and text without a final newline still has a last line.
* **Word** — a maximal run of letters, digits and underscores. An apostrophe
  (``'`` or ``’``) belongs to the word only when it sits between two of those
  characters, so ``don't`` stays one word while ``'quoted'`` loses its quotes.
* **Sentence** — ends at a run of ``.``, ``!`` or ``?`` that is followed by
  whitespace or the end of the text, and only when a word character has
  appeared since the previous sentence ended. That keeps ``3.14`` and ``e.g.``
  intact and stops a leading ``...`` from counting as a sentence.
* **Character** — one Unicode code point (not a UTF-16 unit, not a byte).
* **Byte** — one byte of the UTF-8 encoding.
* **Whitespace** — exactly the six ASCII whitespace characters
  (space, tab, line feed, carriage return, vertical tab, form feed). Using a
  fixed set instead of each language's Unicode whitespace table keeps the three
  implementations comparable.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Optional, Sequence

#: Characters that separate words and count as whitespace for sentence breaks.
WHITESPACE = frozenset(" \t\n\r\v\f")

#: Characters that may end a sentence.
TERMINATORS = frozenset(".!?")

#: Apostrophes that glue two parts of a word together (typewriter, typographic).
APOSTROPHES = frozenset("'\u2019")

#: Joining characters that are never letters but still belong to a word.
_JOINERS = frozenset("_")


def is_word_char(ch: str) -> bool:
    """True for letters, decimal digits and ``_`` — the characters of a word."""
    return ch.isalpha() or ch.isdecimal() or ch in _JOINERS


def is_apostrophe(ch: str) -> bool:
    """True for the apostrophes that may sit inside a word."""
    return ch in APOSTROPHES


def is_terminator(ch: str) -> bool:
    """True for ``.``, ``!`` and ``?``."""
    return ch in TERMINATORS


def is_space(ch: str) -> bool:
    """True for the six ASCII whitespace characters."""
    return ch in WHITESPACE


def tokenize(text: str) -> List[str]:
    """Split *text* into words (see the module docstring for the rule)."""
    tokens: List[str] = []
    length = len(text)
    index = 0
    while index < length:
        if not is_word_char(text[index]):
            index += 1
            continue

        start = index
        index += 1
        while index < length:
            ch = text[index]
            if is_word_char(ch):
                index += 1
            elif is_apostrophe(ch) and index + 1 < length and is_word_char(text[index + 1]):
                # "don't": the apostrophe is inside the word, so keep it.
                index += 1
            else:
                break
        tokens.append(text[start:index])
    return tokens


def count_lines(text: str) -> int:
    """Number of lines in *text*."""
    if not text:
        return 0
    newlines = text.count("\n")
    return newlines if text.endswith("\n") else newlines + 1


def count_sentences(text: str) -> int:
    """Number of sentences in *text*, by the rule in the module docstring."""
    sentences = 0
    has_content = False
    index = 0
    length = len(text)
    while index < length:
        ch = text[index]
        if is_word_char(ch):
            has_content = True
            index += 1
            continue
        if not is_terminator(ch):
            index += 1
            continue

        end = index
        while end < length and is_terminator(text[end]):
            end += 1
        if has_content and (end == length or is_space(text[end])):
            sentences += 1
            has_content = False
        index = end

    if has_content:
        sentences += 1
    return sentences


@dataclass(frozen=True)
class TextMetrics:
    """The five numbers reported for one input."""

    lines: int
    words: int
    characters: int
    bytes: int
    sentences: int


def measure(text: str, tokens: Optional[Sequence[str]] = None) -> TextMetrics:
    """Collect the metrics of *text*.

    *tokens* may be passed in when the caller already tokenized the text, so a
    full analysis walks the input only once.
    """
    word_count = len(tokens) if tokens is not None else len(tokenize(text))
    return TextMetrics(
        lines=count_lines(text),
        words=word_count,
        characters=len(text),
        bytes=len(text.encode("utf-8")),
        sentences=count_sentences(text),
    )
