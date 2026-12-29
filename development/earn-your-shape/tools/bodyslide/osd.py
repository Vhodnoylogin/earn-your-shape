"""Read sparse BodySlide offsets and write a separate, small OSD v1 file."""
from __future__ import annotations

from struct import Struct

import numpy as np

# Magic and all integer fields are little endian. No native struct padding.
HEADER = Struct("<4sII")
COUNT = Struct("<H")
ENTRY = np.dtype([("index", "<u2"), ("offset", "<f4", (3,))])
MAGIC = b"\x00DSO"


def read_osd(data: bytes) -> dict[bytes, np.ndarray]:
    if len(data) < HEADER.size:
        raise ValueError("Truncated OSD header")
    magic, version, count = HEADER.unpack_from(data)
    if (magic, version) != (MAGIC, 1):
        raise ValueError("Expected a BodySlide OSD version 1")
    result = {}
    pos = HEADER.size
    for _ in range(count):
        if pos == len(data):
            raise ValueError("Missing OSD field")
        size = data[pos]
        pos += 1
        if not size or pos + size + COUNT.size > len(data):
            raise ValueError("Invalid OSD field name")
        name = data[pos:pos + size]
        pos += size
        n, = COUNT.unpack_from(data, pos)
        pos += COUNT.size
        end = pos + n * ENTRY.itemsize
        if end > len(data) or name in result or b"\0" in name:
            raise ValueError("Truncated or ambiguous OSD field")
        result[name] = np.frombuffer(data, dtype=ENTRY, count=n, offset=pos)
        pos = end
    if pos != len(data):
        raise ValueError("Unexpected trailing OSD bytes")
    return result


def expand(rows: np.ndarray, count: int) -> np.ndarray:
    indices = rows["index"]
    if (not 0 < count <= 65536 or np.any(indices >= count)
            or len(np.unique(indices)) != len(indices) or not np.isfinite(rows["offset"]).all()):
        raise ValueError("OSD indices or offsets do not match this NIF")
    delta = np.zeros((count, 3), dtype=np.float64)
    delta[indices] = rows["offset"]
    return delta


def write_osd(fields: dict[str, np.ndarray]) -> bytes:
    data = bytearray(HEADER.pack(MAGIC, 1, len(fields)))
    for name, delta in fields.items():
        key = name.encode("ascii")
        if not 0 < len(key) < 256 or b"\0" in key:
            raise ValueError("Invalid OSD name")
        if (delta.ndim != 2 or delta.shape[1] != 3 or len(delta) > 65536
                or not np.isfinite(delta).all() or np.abs(delta).max(initial=0) > np.finfo(np.float32).max):
            raise ValueError("Invalid OSD offsets")
        values = delta.astype("<f4")
        active = np.flatnonzero(values.any(axis=1))
        if not 0 < len(active) <= 65535:
            raise ValueError(f"Empty or oversized OSD field {name}")
        rows = np.empty(len(active), dtype=ENTRY)
        rows["index"] = active
        rows["offset"] = values[active]
        data += bytes([len(key)]) + key + COUNT.pack(len(rows)) + rows.tobytes()
    return bytes(data)
