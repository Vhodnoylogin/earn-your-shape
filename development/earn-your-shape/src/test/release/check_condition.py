"""Verify full SkyUI rows and ownership in a completed managed menu test."""
import json
from pathlib import Path
import sys


def require(value, message):
    if not value:
        raise ValueError(message)


def verify(receipt):
    result = json.loads(receipt.read_bytes())
    run = Path(result["run"])
    state = json.loads((run / "state.json").read_bytes())
    require(result["result"] == "passed" and state["result"] == "passed", "Incomplete scenario")
    require(result["restored"] and result["launchNoticeClosed"] and state["restored"]
            and not state["restoreErrors"] and state["saveCustody"]["status"] == "unchanged",
            "Restoration or queue closure unconfirmed")
    require(state["gameTermination"]["kind"] == "normal_close"
            and state["gameTermination"]["exitCode"] == 0, "Abnormal exit")
    checks = state["checks"]

    def rows(name):
        return [step["observation"]["value"] for step in checks if step["name"] == name]

    conditions, balances = rows("Six signed conditions"), rows("Balance settings")
    require(len(conditions) == len(balances) == 3, "Missing page")
    for index, (condition, balance) in enumerate(zip(conditions, balances)):
        trained = index == 2
        # Compare the whole name after Papyrus string interning, never just a suffix.
        for group, name in enumerate(("arms", "shoulders", "chest", "core", "back", "legs")):
            row = 4 + group // 2 * 12 + group % 2
            require(condition[row]["text"].casefold() == name, name)
            score = "+5.6" if name == "core" else "+5.8"
            load = "0.96" if name == "core" else "1.00"
            require(condition[row + 2]["strValue"] == (score if trained else "+0.0") + " / --", "score")
            require(condition[row + 4]["strValue"] == (load if trained else "0.00") + " / 1.00", "load")
            require((condition[row + 6]["strValue"] != "--") == trained, "last training")
            capped = trained and name != "core"
            require(condition[row + 10]["strValue"].casefold() == ("daily cap" if capped else "ready"), "cap")
        require(balance[0]["strValue"].casefold() == ("custom" if trained else "balanced"), "preset")
        require([v["numValue"] for v in balance[2:12]] == [50 if trained else 100] + [100] * 9, "sliders")
    return {"run": state["id"], "edition": state["gameEdition"], "steps": len(checks),
            "arm": next(x["observation"]["returned"] for x in checks if x["name"] == "Restored half gain")}


if __name__ == "__main__":
    print(json.dumps(verify(Path(sys.argv[1]))))
