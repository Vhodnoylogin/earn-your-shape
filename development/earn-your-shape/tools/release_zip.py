"""Deterministic ZIP writer for reviewed release members."""
from __future__ import annotations

from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


def write_verified(output: Path, members: dict[str, bytes], *, level=9, replace=False, attributes=0x20):
    if not members or output.suffix.lower() != ".zip":
        raise ValueError("Expected release content and a ZIP destination")
    if len({path.casefold() for path in members}) != len(members):
        raise ValueError("Duplicate case-insensitive archive paths")
    for name in members:
        if ("\\" in name or ":" in name or "\0" in name or
                any(part in ("", ".", "..") or part.endswith((" ", ".")) for part in name.split("/"))):
            raise ValueError(f"Expected a relative file path in the release: {name}")
    output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output, "w" if replace else "x") as archive:
        for name, data in sorted(members.items()):
            entry = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            entry.create_system = 0
            entry.external_attr = attributes
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED, compresslevel=level)
    with ZipFile(output) as check:
        if check.namelist() != sorted(members) or any(check.read(k) != v for k, v in members.items()):
            raise ValueError(f"ZIP differs from its inputs: {output}")
