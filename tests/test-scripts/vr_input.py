"""Simulated VR controller input through tools/WmrSimHost. The game sees it the way it sees the
real controllers. The host must run (`WmrSimHost.exe run 0`)."""
import time

from game_api import simhost

# Long enough for the plugin's input callback to see the press and the release.
PRESS_S = 0.06


def set_rotation(hand, rotation):
    """Controller rotation (yaw, pitch, roll) in degrees relative to the simulated body."""
    simhost.send({"cmd": "pose", "hand": hand, "rotation": [round(v, 3) for v in rotation]})


def click_trigger(hand):
    simhost.send({"cmd": "analog", "hand": hand, "button": "trigger", "value": 1.0})
    time.sleep(PRESS_S)
    simhost.send({"cmd": "analog", "hand": hand, "button": "trigger", "value": 0.0})


def click_grip(hand):
    simhost.send({"cmd": "button", "hand": hand, "button": "grip", "down": True, "ms": int(PRESS_S * 1000)})
    time.sleep(PRESS_S)


def hold_stick(hand, x, y, seconds):
    """Holds the thumbstick for `seconds`, then releases it. Returns when it is released."""
    simhost.stick(hand, x, y, ms=int(seconds * 1000))
    time.sleep(seconds + 0.03)
