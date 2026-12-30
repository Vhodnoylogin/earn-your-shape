"""Read NIF pairs and named TRIP offsets through an installed MorphBench."""
from __future__ import annotations

from dataclasses import dataclass
from hashlib import file_digest
from pathlib import Path, PurePosixPath
import sys

import numpy as np

def identity(name: str) -> str:
    # Match SKEE and lp::sameMorphIdentity without Unicode case folding.
    return name.translate(ASCII_LOWER)


ASCII_LOWER = str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")


@dataclass
class Shape:
    name: str
    low: np.ndarray
    high: np.ndarray
    faces: np.ndarray
    deltas: dict[str, np.ndarray]
    palettes: tuple[dict, dict] | None = None

    def points(self, weight: float) -> np.ndarray:
        if weight == 0:
            return self.low
        if weight == 1:
            return self.high
        return self.low * (1 - weight) + self.high * weight


@dataclass
class Piece:
    label: str
    shapes: dict[str, Shape]
    binding: str


def _relative(value: str) -> str:
    path = PurePosixPath(value.replace("\\", "/"))
    if path.is_absolute() or ".." in path.parts or ":" in value or path.suffix.lower() != ".tri":
        raise ValueError("Invalid BODYTRI path")
    return str(path).casefold().removeprefix("meshes/")


def binding(low, high, tri: Path) -> str:
    paths = []
    for model in (low, high):
        links = {_relative(s) for s in model.body_tri_bindings or ()}
        if len(links) != 1:
            raise ValueError("Missing or ambiguous BODYTRI declaration")
        paths.append(links.pop())
    if paths[0] != paths[1] or not tri.as_posix().casefold().endswith("/meshes/" + paths[0]):
        raise ValueError("BODYTRI mismatch between NIF weights or selected TRI")
    return paths[0]


def geometry(low, high, morphs, targets: set[str]) -> dict[str, Shape]:
    if low.duplicate_shape_names or high.duplicate_shape_names or not high.shapes:
        raise ValueError("Duplicate or empty NIF shapes")
    if low.shapes.keys() != high.shapes.keys():
        raise ValueError("Shape names differ across weights")
    if morphs.kind != "TRIP" or not morphs.by_shape or morphs.by_shape.keys() - high.shapes.keys():
        raise ValueError("Expected body TRIP with matching NIF shape names")
    shapes = {}
    wanted = {identity(name): name for name in targets}
    for name, mesh in high.shapes.items():
        other = low.shapes[name]
        count = len(mesh.verts)
        if not count or mesh.verts.shape != other.verts.shape or not np.array_equal(mesh.tris, other.tris):
            raise ValueError(f"{name}: inconsistent indexed topology at weights 0 and 100")
        if (not np.isfinite(mesh.verts).all() or not np.isfinite(other.verts).all()
                or not mesh.tris.size or mesh.tris.min() < 0 or mesh.tris.max() >= count):
            raise ValueError(f"{name}: invalid NIF geometry")
        deltas = {}
        seen = set()
        for control, morph in morphs.by_shape.get(name, {}).items():
            key = identity(control)
            if key in seen:
                raise ValueError(f"{name}: ambiguous SKEE identity {control}")
            seen.add(key)
            idx = morph.indices
            if not idx.size:
                continue
            if idx.min() < 0 or idx.max() >= count or not np.isfinite(morph.offsets).all():
                raise ValueError(f"{name}: invalid TRIP position data for {control}")
            if key in wanted:
                if len(np.unique(idx)) != len(idx):
                    raise ValueError(f"{name}: repeated vertex in {control}")
                values = np.zeros_like(mesh.verts)
                values[idx] = morph.offsets
                if values.any():
                    deltas[wanted[key]] = values
        frames = (getattr(other, "skin_to_bone", {}), getattr(mesh, "skin_to_bone", {}))
        shapes[name] = Shape(name, other.verts, mesh.verts, mesh.tris, deltas, frames)
    return shapes


class Reader:
    """Load only local installed inputs. Do not resolve a path from inside a NIF."""

    def __init__(self, host: Path, scratch: Path, *, flexion=False):
        host = host.resolve(strict=True)
        if not (host / "app/morphbench").is_dir():
            raise ValueError("Expected an installed MorphBench root")
        sys.path.insert(0, str(host / "app"))
        from morphbench.config import Config
        self.cfg = Config(scratch / "regional-morphbench.json")
        if self.cfg.pynifly_root().resolve() != host / "launcher/vendor/io_scene_nifly":
            raise ValueError("Use MorphBench's bundled PyNifly")
        self.inputs: dict[Path, str] = {}
        self.rigs = {} if flexion else None

    def read(self, spec: dict, base: Path, targets: set[str], label: str) -> Piece:
        from morphbench.common.model import BodyModel
        from morphbench.morphs import MorphSet

        if not isinstance(spec, dict) or set(spec) - {"nif", "tri"}:
            raise ValueError(f"{label}: expected nif and optional tri")
        high_path = (base / spec["nif"]).resolve(strict=True)
        if not high_path.name.lower().endswith("_1.nif"):
            raise ValueError(f"{label}: expected the _1.nif of a weight pair")
        stem = high_path.name[:-6]
        low_path = high_path.with_name(stem + "_0.nif").resolve(strict=True)
        tri = ((base / spec["tri"]) if "tri" in spec else high_path.with_name(stem + ".tri")).resolve(strict=True)
        low = BodyModel.from_nif(low_path, self.cfg)
        high = BodyModel.from_nif(high_path, self.cfg)
        try:
            key = binding(low, high, tri)
            morphs = MorphSet.from_file(tri, self.cfg, model=high)
            shapes = geometry(low, high, morphs, targets)
        except ValueError as error:
            raise ValueError(f"{label}: {error}") from error
        for path, data in ((low_path, low), (high_path, high), (tri, morphs)):
            if self.inputs.setdefault(path, data.source_sha256) != data.source_sha256:
                raise ValueError(f"{label}: input changed while reading")
        if self.rigs is not None:
            self.rigs[label] = high
        return Piece(label, shapes, key)

    def verify_sources(self):
        for path, digest in self.inputs.items():
            with path.open("rb") as stream:
                if file_digest(stream, "sha256").hexdigest() != digest:
                    raise ValueError(f"Input changed before profile export: {path.name}")
