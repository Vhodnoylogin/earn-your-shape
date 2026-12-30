"""Shared SE scenario steps. No credentials, save data or launch operations."""
from __future__ import annotations

PLAYER = "0x00000014"
BASE = "0x00000007"
APPLE = "0x00064B2E"


class Sequence:
    def __init__(self, label: str):
        if not label.isalnum():
            raise ValueError("Use a unique alphanumeric trial name")
        self.label = label
        self.steps = []

    def step(self, name, tool, args, checks=None, poll=False):
        row = dict(name=name, tool=tool, args=args, timeout=25)
        if checks:
            row["assert"] = [
                {"path": path, op: value}
                for path, expected in checks.items()
                for op, value in (expected if isinstance(expected, dict) else dict(equals=expected)).items()
            ]
        else:
            row["observe"] = True
        if poll:
            row["poll"] = True
        self.steps.append(row)

    def call(self, name, script, function, args, expected=None, *, subject=None, poll=False):
        params = dict(action="call", script=script, function=function, args=args, timeoutMs=10000)
        checks = {"called": True}
        if expected is not None:
            checks["returned"] = expected
        if subject is not None:
            params["self"] = dict(form=subject)
        self.step(name, "papyrus", params, checks, poll=poll)

    def await_value(self, name, read, expected):
        self.call(name, "LPReleaseRead", read, [dict(form=PLAYER)], expected, poll=True)

    def wait(self, reason, seconds):
        self.call("Wait for " + reason, "LPReleaseRead", "Settle", [seconds], True)

    def sample_shape(self, label, subject, shape, indices):
        form = int(subject, 16)
        args = dict(extension="autotest.geometry", version="1.0.2", operation="sample",
                    request=dict(targetFormId=form))
        self.step("Inventory " + label, "test-extension", args,
                  {"result.actor.form": form, "result.geometry.status": "inventory", "result.truncated": False})
        selection = dict(name=shape, indices=indices, topology=True)
        sample = dict(args, request=dict(args["request"], selection=selection))
        self.step("Vertices " + label, "test-extension", sample,
                  {"result.actor.form": form, "result.truncated": False,
                   "result.geometry.status": "available", "result.geometry.vertexStatus": "available"})

    def checkpoint(self, day):
        self.step(f"Calendar day {day}", "inspect", {"kind": "scene"}, {
            "daysPassed": {"min": day + .3, "max": day + .66},
            "cell.editorId": "QASmoke", "playerLoaded": True,
        })

    def day(self, number):
        self.call(f"Accelerated day {number}", "LPReleaseClock", "AdvanceTo", [number + .36], True)
        if number in (1, 30, 90):
            self.checkpoint(number)
            self.call(f"Restore timescale {number}", "GlobalVariable", "GetValue", [], 20., subject="0x0000003A")

    def save_and_reload(self, tag, *, cell=None):
        for action, checks in (
            ("save_game", {"save.completed": True, "save.ownedByAttempt": True, "save.cell.formId": "0x00032AE7"}),
            ("load_game", {"lifecycle.worldReady": True, "lifecycle.pidChanged": False,
                           "lifecycle.generationChanged": True, "lifecycle.destinationCell.formId": "0x00032AE7"}),
        ):
            if cell:
                field = "save.cell" if action == "save_game" else "lifecycle.destinationCell"
                del checks[field + ".formId"]
                checks[field + ".editorId"] = cell
            request = dict(action=action, scope="owned-disposable-profile", saveTag=tag)
            self.step(action + " " + tag, "platform", dict(operation="input.perform", request=request), checks)
            self.steps[-1]["timeout"] = 120

    def meals(self, count, eat=None):
        apple = {"form": APPLE}
        self.call("Empty test stock", "ObjectReference", "GetItemCount", [apple], 0, subject=PLAYER)
        self.call("Stock test food", "ObjectReference", "AddItem", [apple, count, True], subject=PLAYER)
        self.call("Test stock", "ObjectReference", "GetItemCount", [apple], count, subject=PLAYER)
        for i in range(1, (count if eat is None else eat) + 1):
            self.consume_apple(i, count)

    def consume_apple(self, index, count, settle=.45):
        apple = {"form": APPLE}
        self.call(f"Consume apple {index}", "Actor", "EquipItem", [apple, False, True], subject=PLAYER)
        self.wait(f"consumption {index}", settle)
        self.call(f"Stock after {index}", "ObjectReference", "GetItemCount", [apple], count - index, subject=PLAYER)
