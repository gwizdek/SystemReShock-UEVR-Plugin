"""Turns and walks the player with the simulated head and left stick, with position feedback."""
import math
import time

import simhost
import uevr

REACHED_CM = 40
BURST_MS = 500
MAX_STEPS = 60


def normalize(angle):
    return (angle + 180.0) % 360.0 - 180.0


def face(yaw):
    """Turns the body until the pawn's yaw is within 2 degrees of yaw."""
    if uevr.ensure_unpaused():
        time.sleep(0.5)
    for _ in range(3):
        delta = normalize(yaw - uevr.pawn_pose()[3])
        if abs(delta) <= 2:
            return
        simhost.turn(delta)
        time.sleep(0.3)


def walk_to(x, y, log=print):
    """Walks in short stick bursts, re-aiming each time. Returns True when within REACHED_CM."""
    for _ in range(MAX_STEPS):
        px, py, pz, yaw = uevr.pawn_pose()
        distance = math.hypot(x - px, y - py)
        log(f"  at ({px:.0f}, {py:.0f}, {pz:.0f}) yaw {yaw:.1f}, {distance:.0f} cm to go")
        if distance <= REACHED_CM:
            return True
        face(math.degrees(math.atan2(y - py, x - px)))
        simhost.stick("left", 0, 1.0 if distance > 150 else 0.5, BURST_MS)
        time.sleep(BURST_MS / 1000 + 0.15)
    return False


def walk(waypoints, log=print):
    if uevr.ensure_unpaused():
        log("closed the pause menu")
        time.sleep(0.5)
    for x, y in waypoints:
        log(f"waypoint ({x:.0f}, {y:.0f})")
        if not walk_to(x, y, log):
            log("  not reached")
            return False
    return True


def _symbol(height, floor):
    if height is None:
        return " "
    if height > floor + 15:
        return "#"
    if height >= floor - 15:
        return "="
    if height <= 15:
        return "."
    return str(min(9, int(height / 20)))


def height_map(radius=800, step=50, marks=None):
    """ASCII floor map around the player: '=' its floor, '.' z ~ 0, digits = height / 20 cm,
    '#' higher than its floor, 'P' the player. marks maps (x, y) to one character."""
    px, py, pz, _ = uevr.pawn_pose()
    floor = pz - 82
    lines = [f"rows: y {py + radius:.0f} down to {py - radius:.0f}; columns: x {px - radius:.0f} to {px + radius:.0f}"]
    for y in range(int(py + radius), int(py - radius) - 1, -step):
        row = ""
        for x in range(int(px - radius), int(px + radius) + 1, step):
            row += _mark(x, y, px, py, step, marks) or _symbol(uevr.trace_down(x, y), floor)
        lines.append(f"{y:7d} {row}")
    return "\n".join(lines)


def _mark(x, y, px, py, step, marks):
    if abs(x - px) < step / 2 and abs(y - py) < step / 2:
        return "P"
    for (mx, my), char in (marks or {}).items():
        if abs(x - mx) < step / 2 and abs(y - my) < step / 2:
            return char
    return None
