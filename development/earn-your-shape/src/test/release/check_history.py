"""Check managed EYS history_events.py results before removing temporary runs."""
import json
from pathlib import Path
import sys

from check_condition import require


def verify(path):
    result = json.loads(path.read_bytes())
    state = json.loads((Path(result["run"]) / "state.json").read_bytes())
    require(result["result"] == state["result"] == "passed", "Scenario failed")
    require(result["restored"] and result["launchNoticeClosed"] and state["restored"]
            and not state["restoreErrors"] and state["saveCustody"]["status"] == "unchanged",
            "Restoration or ticket closure not confirmed")
    require(state["gameTermination"]["kind"] == "normal_close"
            and state["gameTermination"]["exitCode"] == 0, "Unexpected exit")
    observations = {row["name"]: row["observation"] for row in state["checks"] if "observation" in row}
    start, end = ("VR baseline", "VR end") if "Virtual devices" in observations else ("Initial world", "Calendar 18")
    elapsed = observations[end]["daysPassed"] - observations[start]["daysPassed"]
    require(1 < elapsed < 2, "Calendar outside grace period")
    rows = observations["Real day baseline and exercise changes"]["value"]
    for i in range(6):
        row = 6 + i // 2 * 12 + i % 2
        require(rows[row + 2]["strValue"] == ("0.96" if i == 3 else "1.00") + " / 1.00", "Load")
        require(rows[row + 4]["strValue"].endswith(" h ago"), "Training time")
        require(rows[row + 6]["strValue"].endswith(" h"), "Grace")
        require(rows[row + 8]["strValue"].casefold() == ("ready" if i == 3 else "daily cap"), "Limit")
    names = ("Disabled food ignored", "No retroactive credit", "Single credit 2",
             "Single credit 3", "Still two credits")
    reserve = [observations[key]["returned"] for key in names]
    for i in (2, 3):
        require(.009 < reserve[i] - reserve[i - 1] < .011, "Missed or duplicate apple")
    require(-.004 < reserve[4] - reserve[3] <= 0, "Delayed credit")
    print(state["id"], elapsed, reserve)


if __name__ == "__main__":
    for file in sys.argv[1:]:
        verify(Path(file))
