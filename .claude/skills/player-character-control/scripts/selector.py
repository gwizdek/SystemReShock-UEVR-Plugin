"""Selects a hotbar item through the plugin's VR item selector, the way a player does.

Holding the right stick click opens the selector (_BP_VRBody_C.ItemSelectorRight) in front of
the right hand. While it is held, the plugin highlights the slot that the right hand's widget
pointer (WidgetInteractionRight) hovers. Releasing the click activates that slot. select()
holds the click, turns the simulated right controller until the pointer hovers the slot,
releases, and puts the controller back.
"""
import math
import re
import time

import navigation
import simhost
import uevr

OPEN_WAIT_S = 0.5
POSE_SETTLE_S = 0.12
PROBE_DEG = 5
MAX_STEPS = 8
CENTERED_DEG = 3
EQUIP_WAIT_S = 1.5


def _slot_components():
    body = uevr.vr_body()
    return (uevr.field_address(body, "WidgetInteractionRight"),
            [s["address"] for s in uevr.field(uevr.field_address(body, "ItemSelectorRight"), "HotbarSlots")])


def slots():
    """[(index, slot component, item object or None)] for every hotbar slot."""
    _, components = _slot_components()
    result = []
    for index, component in enumerate(components):
        widget = uevr.call(component, "GetWidget")
        item = uevr.field(widget["address"], "SlottableObject") if widget else None
        result.append((index, component, item if isinstance(item, dict) else None))
    return result


def item_name(item):
    """WEAPON_SparqBeam_C_2147432385 -> WEAPON_SparqBeam"""
    return re.sub(r"_C(_\d+)?$", "", item["fullName"].split(".")[-1]) if item else "-"


def find_slot(text):
    """A slot by number or by part of its item's name (case does not matter)."""
    entries = slots()
    if text.isdigit():
        return entries[int(text)]
    for entry in entries:
        if entry[2] and text.lower() in item_name(entry[2]).lower():
            return entry
    raise RuntimeError(f"no hotbar slot holds '{text}'")


def _angles(vector):
    return (math.degrees(math.atan2(vector[1], vector[0])),
            math.degrees(math.atan2(vector[2], math.hypot(vector[0], vector[1]))))


def _error(pointer, component):
    forward = uevr.call(pointer, "GetForwardVector")
    origin = uevr.location(pointer, component=True)
    target = uevr.location(component, component=True)
    now = _angles((forward["x"], forward["y"], forward["z"]))
    wanted = _angles([target[i] - origin[i] for i in range(3)])
    return navigation.normalize(wanted[0] - now[0]), wanted[1] - now[1]


def _set_rotation(rotation):
    simhost.send({"cmd": "pose", "hand": "right", "rotation": [round(v, 2) for v in rotation]})
    time.sleep(POSE_SETTLE_S)


def _measure_gains(pointer, component, rotation):
    """Pointer degrees per controller degree, measured while the selector is open."""
    base = _error(pointer, component)
    gains = []
    for axis in (0, 1):
        probe = list(rotation)
        probe[axis] += PROBE_DEG
        _set_rotation(probe)
        moved = _error(pointer, component)
        gains.append(((base[0] - moved[0]) / PROBE_DEG, (base[1] - moved[1]) / PROBE_DEG))
        _set_rotation(rotation)
    return gains


def _point_at(pointer, component, rotation):
    """Turns the controller until the pointer hovers component. Returns True when it does."""
    (a, b), (c, d) = _measure_gains(pointer, component, rotation)
    det = a * d - b * c
    for _ in range(MAX_STEPS):
        error = _error(pointer, component)
        hovered = (uevr.call(pointer, "GetHoveredWidgetComponent") or {}).get("address")
        if hovered == component and max(abs(error[0]), abs(error[1])) < CENTERED_DEG:
            return True
        rotation = [rotation[0] + (error[0] * d - c * error[1]) / det,
                    rotation[1] + (a * error[1] - b * error[0]) / det, rotation[2]]
        _set_rotation(rotation)
    return (uevr.call(pointer, "GetHoveredWidgetComponent") or {}).get("address") == component


def select(text, log=print):
    """Selects the slot by number or item name. Returns True when the pointer hovered the slot
    at release. Activating a slot uses its item: a weapon is equipped, a consumable is used."""
    if uevr.ensure_unpaused():
        time.sleep(0.5)
    index, component, item = find_slot(text)
    pointer, _ = _slot_components()
    start = list(simhost.status()["right"]["rotation"])
    simhost.send({"cmd": "button", "hand": "right", "button": "stick_click", "down": True})
    try:
        time.sleep(OPEN_WAIT_S)
        hovered = _point_at(pointer, component, start)
    finally:
        simhost.send({"cmd": "button", "hand": "right", "button": "stick_click", "down": False})
        time.sleep(EQUIP_WAIT_S)
        _set_rotation(start)
    log(f"slot {index} ({item_name(item)}) {'selected' if hovered else 'not hovered at release'}")
    return hovered
