"""Aims the weapon in the right hand, fires it, and interacts.

The game attaches the player's camera (PlayerCamera) to the weapon (socket "Laser"), so both
the shot and the interact trace follow the right hand. aim_at turns the simulated right
controller in small steps and reads the camera direction back from the game until it points
at the target. A shot counts only when the magazine count drops: the trigger reaches the game
even when the weapon cannot fire.
"""
import math
import time

import navigation
import pathing
import simhost
import uevr

# Measured: one degree of simulated controller yaw / pitch turns the aim by this much
# (aim yaw, aim pitch). Positive controller yaw turns the aim to the left (lower game yaw).
GAINS = ((-1.0, 0.0), (-0.06, 0.98))
POSE_SETTLE_S = 0.08
AIM_TOLERANCE_DEG = 1.0
FIRE_TOLERANCE_DEG = 4.0
TRIGGER_MS = 120
SHOT_WAIT_S = 0.3
RETREAT_CM = 500
AIM_HEIGHT_CM = 20


def camera():
    return uevr.field_address(uevr.player()["pawn"]["address"], "PlayerCamera")


def inventory():
    return uevr.field_address(uevr.player()["pawn"]["address"], "COMP_HackerInventory")


def weapon():
    """The equipped weapon item, which holds CurrentMagazineAmmo."""
    return uevr.field_address(inventory(), "CurrentEquippedWeapon")


def obstructed():
    """The game's own flag: something is too close in front of the weapon, so it cannot fire.
    Walls and enemies in melee range both set it."""
    return bool(uevr.field(inventory(), "IsWeaponObstructed"))


def _angles(vector):
    return (math.degrees(math.atan2(vector[1], vector[0])),
            math.degrees(math.atan2(vector[2], math.hypot(vector[0], vector[1]))))


def aim_error(cam, target):
    """(yaw, pitch) degrees from where the weapon points to target."""
    forward = uevr.call(cam, "GetForwardVector")
    origin = uevr.location(cam, component=True)
    now = _angles((forward["x"], forward["y"], forward["z"]))
    wanted = _angles([target[i] - origin[i] for i in range(3)])
    return navigation.normalize(wanted[0] - now[0]), wanted[1] - now[1]


def _rotate_controller(yaw_error, pitch_error):
    (a, b), (c, d) = GAINS
    det = a * d - b * c
    rotation = list(simhost.status()["right"]["rotation"])
    rotation[0] += (yaw_error * d - c * pitch_error) / det
    rotation[1] += (a * pitch_error - b * yaw_error) / det
    simhost.send({"cmd": "pose", "hand": "right", "rotation": [round(v, 2) for v in rotation]})
    time.sleep(POSE_SETTLE_S)


def aim_at(target, steps=6, tolerance=AIM_TOLERANCE_DEG):
    """Turns the right controller until the weapon points at target (x, y, z). Returns the error."""
    cam = camera()
    error = aim_error(cam, target)
    for _ in range(steps):
        if abs(error[0]) < tolerance and abs(error[1]) < tolerance:
            break
        _rotate_controller(*error)
        error = aim_error(cam, target)
    return error


def ray_hit(length_cm=3000):
    """The actor (dict with address and fullName) that the weapon's aim ray hits, or None."""
    cam = camera()
    origin = uevr.location(cam, component=True)
    forward = uevr.call(cam, "GetForwardVector")
    end = {k: origin[i] + forward[k] * length_cm for i, k in enumerate("xyz")}
    return uevr.post("/world/line_trace", {"start": dict(zip("xyz", origin)), "end": end}).get("actor")


def can_see(actor):
    """True when a ray from the weapon to the actor hits nothing else first. Check from the
    weapon, not from head height: a half-height wall can block one and not the other."""
    origin = uevr.location(camera(), component=True)
    hit = uevr.post("/world/line_trace", {"start": dict(zip("xyz", origin)),
                                          "end": dict(zip("xyz", uevr.location(actor)))})
    return (hit.get("actor") or {}).get("address") == actor


def fire():
    """Pulls the right trigger once. Returns True when a round left the magazine."""
    item = weapon()
    before = uevr.field(item, "CurrentMagazineAmmo")
    simhost.send({"cmd": "analog", "hand": "right", "button": "trigger", "value": 1.0, "ms": TRIGGER_MS})
    time.sleep(SHOT_WAIT_S)
    return uevr.field(item, "CurrentMagazineAmmo") < before


def interact():
    """What the B button (interact) does. The simulated WMR controller has no B button, so this
    calls the pawn's GamepadInteract directly. It uses the same aim target as B."""
    pawn = uevr.player()["pawn"]["address"]
    uevr.call(pawn, "GamepadInteract", {"IsDown": True})
    time.sleep(0.2)
    uevr.call(pawn, "GamepadInteract", {"IsDown": False})


def face(target):
    x, y, _, _ = uevr.pawn_pose()
    navigation.face(math.degrees(math.atan2(target[1] - y, target[0] - x)))


def _start_retreat(enemy, log):
    """Starts walking away from the enemy without turning, so the weapon stays on it."""
    x, y, z, _ = uevr.pawn_pose()
    ex, ey, _ = uevr.location(enemy)
    away = math.hypot(x - ex, y - ey) or 1.0
    goal = (x + (x - ex) / away * RETREAT_CM, y + (y - ey) / away * RETREAT_CM, z - 82)
    try:
        pathing.start(pathing.simplify(pathing.plan(goal))[1:])
        log(f"backing away toward ({goal[0]:.0f}, {goal[1]:.0f})")
    except RuntimeError:
        log("no room to back away")


def shoot(enemy, max_shots=10, timeout_s=20, log=print):
    """Shoots the enemy until its IsAlive is false. Backs away while aiming, because an
    enemy in melee range blocks the weapon. Returns True when the enemy is dead."""
    if uevr.ensure_unpaused():
        time.sleep(0.5)
    face(uevr.location(enemy))
    _start_retreat(enemy, log)
    started, shots = time.time(), 0
    try:
        while uevr.field(enemy, "IsAlive") and shots < max_shots and time.time() - started < timeout_s:
            x, y, z = uevr.location(enemy)
            error = aim_at((x, y, z + AIM_HEIGHT_CM), steps=1)
            if obstructed() or max(abs(error[0]), abs(error[1])) > FIRE_TOLERANCE_DEG:
                continue
            if fire():
                shots += 1
                log(f"{time.time() - started:.1f} s: shot {shots}, aim error {error[0]:.1f} {error[1]:.1f}")
    finally:
        pathing.stop()
    alive = uevr.field(enemy, "IsAlive")
    log(f"{'still alive' if alive else 'dead'} after {shots} shots")
    return not alive
