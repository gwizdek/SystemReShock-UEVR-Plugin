"""Sends commands to tools/WmrSimHost, which owns the simulated WMR headset."""
import json
import subprocess
from pathlib import Path

REPO = Path(__file__).resolve().parents[4]
HOST_EXE = REPO / "tools" / "WmrSimHost" / "bin" / "Release" / "net48" / "WmrSimHost.exe"


def send(command):
    """Runs one host command and returns its "result". Raises on an error reply."""
    out = subprocess.run([str(HOST_EXE), "send", json.dumps(command)], capture_output=True, text=True).stdout
    reply = json.loads(out)
    if not reply.get("ok"):
        raise RuntimeError(reply.get("error", out))
    return reply["result"]


def status():
    return send({"cmd": "status"})


def turn(degrees):
    """Turns the simulated body. The game's yaw changes by the same amount."""
    return send({"cmd": "turn", "degrees": degrees})


def stick(hand, x, y, ms=None):
    command = {"cmd": "stick", "hand": hand, "x": x, "y": y}
    if ms is not None:
        command["ms"] = ms
    return send(command)


def hand_position(hand):
    return list(status()[hand]["position"])


def set_hand_position(hand, position):
    return send({"cmd": "pose", "hand": hand, "position": [round(v, 4) for v in position]})
