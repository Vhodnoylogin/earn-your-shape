"""Check a synthetic SKSE envelope built around the actual LP workbench state."""
from __future__ import annotations

import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "python"))
from check_cosave_inspect import cosave, plugin, record, wire

PARENTS = ("arms", "shoulders", "chest", "core", "back", "legs")
MUSCLES = ("biceps", "triceps", "forearms", "lats", "calves", "glutes")


def assembled(state, *, version=3, inbox=True):
    actor = [0x14, 7, bytes(state).hex(), None, True, True, 0, 14, [], None]
    data = json.dumps({"actors": [actor]}, allow_nan=False, separators=(",", ":")).encode()
    records = [record(b"LPAS", 1, wire(b"LPDF", version, data))]
    if inbox:
        records.append(record(b"LPIN", 4, wire(b"LPIN", 4, b"[]")))
    return cosave(plugin(b"LPYH", *records))


def check_saved(inspector: Path, result, *, invalid=False):
    state = result["state"]
    assert state[:5] == [76, 80, 83, 84, 3] and len(state) == 336
    with tempfile.TemporaryDirectory(prefix="lp-check-save-") as tmp:
        path = Path(tmp) / "sample.skse"

        def inspect(data, expected):
            path.write_bytes(data)
            proc = subprocess.run([str(inspector.resolve(strict=True)), str(path), "--player-replay"],
                                  capture_output=True, timeout=10)
            assert proc.returncode == expected, proc.stderr
            assert path.read_bytes() == data
            if expected:
                assert proc.stderr and not proc.stdout
            else:
                return json.loads(proc.stdout)

        decoded = inspect(assembled(state), 0)
        assert decoded["actorCodecVersion"] == 3 and decoded["pendingReceipts"] == 0
        actor, = decoded["actors"]
        assert actor["id"] == 0x14 and actor["playerReplay"]["state"] == state
        assert actor["regions"] == [result["regions"][k] for k in PARENTS]
        assert actor["muscles"] == {k: result["regions"][k] for k in MUSCLES}
        if invalid:
            corrupt = list(state)
            corrupt[-5] ^= 1
            # The outer envelope checksum is valid in all three rejections.
            inspect(assembled(state, version=2), 1)
            inspect(assembled(state, inbox=False), 1)
            inspect(assembled(corrupt), 1)
