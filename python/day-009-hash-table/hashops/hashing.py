"""FNV-1a 64-bit hashing over the UTF-8 bytes of a key.

The same hash function and the same 64-bit wraparound arithmetic are written
out in the Java and C versions, so the bucket layouts match across all three
languages::

    hash = 0xcbf29ce484222325
    for each byte b of the key's UTF-8 encoding:
        hash ^= b
        hash *= 0x100000001b3   (mod 2^64)

The table capacity is always a power of two, so the home index of a key is
``hash & (capacity - 1)``.
"""

from __future__ import annotations

#: FNV-1a 64-bit offset basis.
FNV_OFFSET_BASIS = 0xCBF29CE484222325

#: FNV-1a 64-bit prime.
FNV_PRIME = 0x100000001B3

#: Mask that keeps arithmetic inside 64 bits.
MASK64 = 0xFFFFFFFFFFFFFFFF


def fnv1a_64(key: str) -> int:
    """Returns the 64-bit FNV-1a hash of *key*'s UTF-8 bytes."""
    value = FNV_OFFSET_BASIS
    for byte in key.encode("utf-8"):
        value ^= byte
        value = (value * FNV_PRIME) & MASK64
    return value


def format_hash(hash_value: int) -> str:
    """Formats a 64-bit hash as 16 lowercase hexadecimal digits."""
    return f"{hash_value:016x}"
