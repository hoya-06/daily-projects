"""The merged configuration: sections, keys, and which layer set which value.

Files are layered in the order they were given. A key defined again by a later
file takes that file's value and keeps its place, so the report order follows
the first file that mentioned it; the number of such replacements is counted as
``overrides``. Within one file a repeated key is a parse error, so an override
can only ever come from a later file.

The global section has the empty name ``""``. It is reported first whenever it
holds a key, and named sections follow in the order they were first seen.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple

from .parser import Document
from .values import KINDS, Value


@dataclass
class Key:
    """One key of a section and the value it finally holds."""

    name: str
    value: Value


class Section:
    """One section: its name and its keys in first-definition order."""

    def __init__(self, name: str) -> None:
        self.name = name
        self.keys: List[Key] = []
        self._positions: Dict[str, int] = {}

    def index_of(self, key: str) -> Optional[int]:
        """The position of *key* in this section, or ``None``."""
        return self._positions.get(key)

    def find(self, key: str) -> Optional[Key]:
        """The key named *key*, or ``None``."""
        position = self._positions.get(key)
        return None if position is None else self.keys[position]

    def set(self, key: str, value: Value) -> None:
        """Adds *key*, or replaces the value of the key already there."""
        position = self._positions.get(key)
        if position is None:
            self._positions[key] = len(self.keys)
            self.keys.append(Key(key, value))
        else:
            self.keys[position].value = value

    def __len__(self) -> int:
        return len(self.keys)


class Config:
    """The sections of every layer, merged."""

    def __init__(self) -> None:
        self.sources: List[str] = []
        self.sections: List[Section] = []
        self.overrides = 0
        self._by_name: Dict[str, Section] = {}

    def section(self, name: str) -> Optional[Section]:
        """The section named *name*, or ``None`` when it holds no key."""
        return self._by_name.get(name)

    def require(self, name: str) -> Section:
        """The section named *name*, created empty when it does not exist yet."""
        existing = self._by_name.get(name)
        if existing is None:
            existing = Section(name)
            self._by_name[name] = existing
            self.sections.append(existing)
        return existing

    def ordered_sections(self) -> List[Section]:
        """The global section first when it holds keys, then creation order."""
        global_section = self._by_name.get("")
        named = [section for section in self.sections if section.name != ""]
        return ([global_section] if global_section is not None else []) + named

    def named_sections(self) -> List[Section]:
        """The sections with a name, in creation order."""
        return [section for section in self.sections if section.name != ""]

    def keys(self) -> List[Tuple[str, Key]]:
        """Every key as ``(section name, key)``, in report order."""
        pairs: List[Tuple[str, Key]] = []
        for section in self.ordered_sections():
            for key in section.keys:
                pairs.append((section.name, key))
        return pairs

    def key_count(self) -> int:
        """How many keys the merged configuration holds."""
        return sum(len(section) for section in self.sections)


def merge(documents: Sequence[Document]) -> Config:
    """Merges parsed files, later ones overriding earlier ones."""
    config = Config()
    for document in documents:
        config.sources.append(document.source)
        for assignment in document.assignments:
            section = config.require(assignment.section)
            if section.index_of(assignment.key) is not None:
                config.overrides += 1
            section.set(assignment.key, assignment.value)
    return config


def type_counts(config: Config) -> Dict[str, int]:
    """How many keys of each kind the merged configuration holds."""
    counts = {kind: 0 for kind in KINDS}
    for _, key in config.keys():
        counts[key.value.kind] += 1
    return counts
