"""The ``--get`` query: grammar, splitting and lookup.

A query names one key of the merged configuration. It is either a bare key,
which means the global section, or a section name and a key joined by a dot,
such as ``server.port``. Section names may themselves contain dots, so the
section part is the longest leading part of the query that names a section the
configuration actually has — ``db.local.host`` finds ``[db.local]`` and ``host``,
while ``db.host`` finds ``[db]`` and ``host``.

A query that names nothing is reported against the text the user typed, and the
kinds of failure are kept apart: a query that breaks the little grammar above is
a usage error, while a well-formed query that matches no key is a lookup error.
Both exit with status 2.
"""

from __future__ import annotations

from typing import Tuple

from .config import Config
from .errors import QueryLookupError, QuerySyntaxError
from .values import Value


def check_query(text: str) -> None:
    """Raises :class:`QuerySyntaxError` when *text* is not a query."""
    if text == "":
        raise QuerySyntaxError("invalid query '': a query must not be empty.")
    if text.endswith("."):
        raise QuerySyntaxError(
            f"invalid query '{text}': a key name is missing after the last '.'."
        )
    if ".." in text:
        raise QuerySyntaxError(
            f"invalid query '{text}': a section or key name is missing between two dots."
        )


def split_query(config: Config, text: str) -> Tuple[str, str]:
    """Splits *text* into ``(section name, key)`` using the sections present."""
    if text.startswith("."):
        return "", text[1:]
    if "." not in text:
        return "", text

    for position in range(len(text) - 1, -1, -1):
        if text[position] != ".":
            continue
        candidate = text[:position]
        if config.section(candidate) is not None:
            return candidate, text[position + 1 :]

    section, _, key = text.partition(".")
    return section, key


def resolve(config: Config, text: str) -> Value:
    """Returns the value *text* names, or raises :class:`QueryLookupError`."""
    section_name, key_name = split_query(config, text)
    section = config.section(section_name)

    if section is None:
        if section_name == "":
            raise QueryLookupError(f"query '{text}': there are no global keys.")
        raise QueryLookupError(f'query \'{text}\': no section named "{section_name}".')

    key = section.find(key_name)
    if key is None:
        where = (
            "the global section"
            if section_name == ""
            else f'section "{section_name}"'
        )
        raise QueryLookupError(f'query \'{text}\': {where} has no key "{key_name}".')
    return key.value
