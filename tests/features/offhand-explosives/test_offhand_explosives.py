"""Offhand explosives: both hands take, arm and throw frag grenades, with the physical throw and
with the aimed throw and its path.

What it checks, in the default display, from test-save_offhand-explosives (Save 45 with the frag
grenade equipped in the right hand):
- the left grip at the hip slot takes the slot explosive: the left hand's explosives handler
  holds the frag manager, also after the grip opens away from the slot, the hand's category is
  HandheldGrenade, the hand mesh shows and the slot shows the placeholder
  (MI_ExplosiveSlotPlaceholder), while the count and the right hand's grenade stay;
- a left grip release in the backpack zone over the left shoulder puts it back: the hand empties,
  nothing leaves the bag and the slot shows the grenade again with its own material;
- a left grip release at the slot puts it back the same way;
- physical throw, left: the trigger without the grip does not arm it; with the grip held it arms
  it; opening the grip during a swing throws it along the swing, one grenade leaves the bag, the
  left hand empties and the right hand keeps its grenade;
- physical throw, right: the trigger with the grip held arms the equipped grenade (the game's arm
  animation); opening the grip during a swing throws it along the swing and the hand draws the
  next one;
- aimed throw (physical_grenade_throw = 0 in the mod's settings file), left: holding the trigger, with
  the grip open, arms the grenade and shows the left path only; the release throws it along the left controller at
  the grenade's throw speed, not along PlayerCamera, which follows the right hand; the path hides;
- aimed throw, right: holding the trigger shows the right path once the game armed the grenade;
  the release throws it along the right controller;
- the MFD: opening it lets go of the left explosive and hides the slot; closing it shows the
  slot again with the grenade's own material and keeps the empty hand's mesh hidden
  (VRBody::show_vr_body must not show it);
- the settings file comes back byte for byte after the aimed steps (plugin_settings.py).

Needs: the game running with UEVR and the UEVR MCP plugin (with POST /api/plugins/custom_event),
and tools/WmrSimHost running (`run 0`). See .claude/rules/automatic-tests.md.

    python tests\\features\\offhand-explosives\\test_offhand_explosives.py
"""
import math
import sys
import time

import explosives
from explosives import (CATEGORY_GRENADE, FRAG, GRIP_FRAME_S, PLACEHOLDER_MATERIAL, Explosives, angle, put_back,
                        put_back_at_slot, set_grip, set_trigger, take_from_slot)
from game_api import simhost, uevr
from hand_moves import HandMoves
from inventory import settled_equipped_weapon
from mfd import Mfd
from plugin_settings import ini_values
from report import Report
from uevr_settings import ATTACH_LERP, mod_value
from vr_input import click_trigger
from waits import wait_stable, wait_until

# Hand poses in front of the body, clear of it: (position in m, rotation).
READY = {"left": ([-0.18, 1.45, -0.25], [0, 0, 0]), "right": ([0.18, 1.45, -0.25], [0, 0, 0])}
# A forward swing, a little upwards; the swing reaches more than the grenade's top throw speed.
SWING_DIRECTION = (0.0, 0.2, -0.98)
SWING_M, SWING_STEPS, SWING_INTERVAL_S = 0.3, 3, 0.012
# The left hand aims this many degrees away from the right hand in the aimed throw.
LEFT_AIM_YAW = 25.0
PHYSICAL_MAX_ANGLE = 25.0
# The aimed throw is compared in the horizontal plane: by the time the test reads the projectile
# (about 0.1 s), gravity has bent its path down a few degrees, but not sideways.
AIMED_MAX_FLAT_ANGLE = 2.0
FRAG_THROW_SPEED = 1200.0
SPEED_TOLERANCE = 0.03
NOT_CAMERA_MIN_ANGLE = 10.0
# How long the hand must keep the explosive after the grip opens, and how long a trigger press
# without the grip must leave it unarmed: a few input frames.
GRIP_OPEN_QUIET_S = 0.3
NOT_ARMED_WAIT_S = 0.3


def wait_for(read, done, timeout_s):
    """The value once done(value) holds, or the last value when it does not happen in time."""
    try:
        return wait_until(read, done, timeout_s=timeout_s)
    except TimeoutError:
        return read()


def ready(moves, hand, rotation=None):
    position, default_rotation = READY[hand]
    before = moves.location(hand)
    moves.pose(hand, position, rotation or default_rotation)
    moves.settle(hand, before)


def flat(vector):
    return vector[0], vector[1], 0.0


def check_throw(report, game, seen, count_before, direction, max_angle, horizontal=False):
    """Checks the projectile a throw spawned against the expected direction, in the horizontal
    plane when `horizontal`. Returns its velocity."""
    new = wait_for(lambda: game.projectiles() - seen, bool, 2.0)
    if not report.check("a projectile was spawned", bool(new)):
        return None
    velocity = game.velocity(next(iter(new)))
    off = angle(flat(velocity), flat(direction)) if horizontal else angle(velocity, direction)
    report.check("it flies along the hand", off <= max_angle, f"{off:.1f} deg off, {math.hypot(*velocity):.0f} units/s")
    count = wait_for(game.frag_count, lambda c: c == count_before - 1, 1.0)
    report.check("one grenade left the bag", count == count_before - 1, f"{count_before} -> {count}")
    return velocity


def check_aimed_speed(report, velocity, aim):
    """The aimed throw leaves at the grenade's throw speed along the aim; gravity changes only the
    vertical part, so the horizontal speeds are compared."""
    expected = FRAG_THROW_SPEED * math.hypot(aim[0], aim[1])
    speed = math.hypot(velocity[0], velocity[1])
    report.check("at the grenade's throw speed", abs(speed - expected) <= SPEED_TOLERANCE * expected,
                 f"horizontal {speed:.0f} units/s, expected {expected:.0f}")


def test_start(report, game, moves):
    report.begin("Start")
    report.check("the frag grenade is equipped in the right hand", settled_equipped_weapon() == FRAG)
    game.remember_frag_manager()
    moves.calibrate("left")
    mesh = uevr.field(game.slot_mesh, "SkeletalMesh") or {}
    report.check("the slot shows the frag grenade with its own material",
                 game.slot_normal() and "Grenades_Frag" in mesh.get("fullName", ""),
                 f"{mesh.get('fullName', 'no mesh').split('.')[-1]}, {game.slot_material()}")


def test_take(report, game, moves):
    report.begin("Left hand takes the slot explosive")
    count = game.frag_count()
    distance = take_from_slot(game, moves)
    held = wait_stable(lambda: game.held("left"), quiet_s=GRIP_OPEN_QUIET_S, timeout_s=2.0)
    report.check("the left hand holds the frag grenade, also after the grip opens away from the slot", held == FRAG,
                 f"{held}, reach {distance:.1f} cm")
    report.check("its category is HandheldGrenade", game.category("left") == CATEGORY_GRENADE, f"{game.category('left')}")
    placeholder = wait_for(game.slot_material, lambda name: name == PLACEHOLDER_MATERIAL, 2.0)
    report.check("the hand mesh shows and the slot shows the placeholder",
                 game.shown(game.left_mesh) and game.shown(game.slot_mesh) and placeholder == PLACEHOLDER_MATERIAL,
                 f"slot material {placeholder}")
    report.check("the count and the right hand's grenade stay", game.frag_count() == count and game.equipped() == FRAG,
                 f"count {count} -> {game.frag_count()}, right {game.equipped()}")


def test_put_back(report, game, moves):
    report.begin("Left hand puts it back over the shoulder")
    count = game.frag_count()
    distance, reaching = put_back(game, moves)
    report.check("the hand is in the backpack zone", reaching, f"{distance:.1f} cm from the left shoulder's backpack socket")
    empty = wait_for(lambda: game.held("left"), lambda held: held is None, 2.0) is None
    report.check("the grip release there empties the hand, nothing leaves the bag", empty and game.frag_count() == count,
                 f"left {game.held('left')}, count {count} -> {game.frag_count()}")
    report.check("the slot shows it again with its own material", wait_for(game.slot_normal, bool, 2.0),
                 f"{game.slot_material()}")


def test_put_back_at_slot(report, game, moves):
    report.begin("Left hand puts it back at the slot")
    take_from_slot(game, moves)
    taken = game.held("left")
    count = game.frag_count()
    distance = put_back_at_slot(game, moves)
    empty = wait_for(lambda: game.held("left"), lambda held: held is None, 2.0) is None
    report.check("the grip release at the slot empties the hand, nothing leaves the bag",
                 taken == FRAG and empty and game.frag_count() == count,
                 f"taken {taken}, {distance:.1f} cm from the slot, left {game.held('left')}, count {count} -> {game.frag_count()}")
    report.check("the slot shows it again with its own material", wait_for(game.slot_normal, bool, 2.0),
                 f"{game.slot_material()}")


def test_left_physical(report, game, moves):
    report.begin("Physical throw, left hand")
    take_from_slot(game, moves)
    ready(moves, "left")
    click_trigger("left")
    report.check("the trigger without the grip does not arm it",
                 wait_for(lambda: game.armed("left"), bool, NOT_ARMED_WAIT_S) is False and game.held("left") == FRAG)
    set_grip("left", True)
    time.sleep(GRIP_FRAME_S)  # the grip must be down in the input frame that sees the trigger
    click_trigger("left")
    report.check("the trigger with the grip held arms it", wait_for(lambda: game.armed("left"), bool, 1.0))
    count, seen = game.frag_count(), game.projectiles()
    moves.swing("left", SWING_DIRECTION, SWING_M, SWING_STEPS, SWING_INTERVAL_S)
    set_grip("left", False)
    check_throw(report, game, seen, count, moves.world_direction(SWING_DIRECTION), PHYSICAL_MAX_ANGLE)
    report.check("the left hand is empty and the right keeps its grenade", game.held("left") is None and game.equipped() == FRAG,
                 f"left {game.held('left')}, right {game.equipped()}")


def test_right_physical(report, game, moves):
    report.begin("Physical throw, right hand")
    ready(moves, "right")
    set_grip("right", True)
    time.sleep(GRIP_FRAME_S)  # the grip must be down in the input frame that sees the trigger
    click_trigger("right")
    report.check("the trigger with the grip held arms it", wait_for(game.equipped_armed, bool, 3.0))
    count, seen = game.frag_count(), game.projectiles()
    moves.swing("right", SWING_DIRECTION, SWING_M, SWING_STEPS, SWING_INTERVAL_S)
    set_grip("right", False)
    check_throw(report, game, seen, count, moves.world_direction(SWING_DIRECTION), PHYSICAL_MAX_ANGLE)
    report.check("the right hand draws the next grenade", wait_stable(game.equipped, quiet_s=0.5, timeout_s=3.0) == FRAG)


def test_aimed_left(report, game, moves):
    report.begin("Aimed throw, left hand")
    take_from_slot(game, moves)
    ready(moves, "left", rotation=[LEFT_AIM_YAW, 0, 0])
    set_trigger("left", 1.0)
    shown = wait_for(lambda: game.shown(game.trail["left"]), bool, 2.0)
    report.check("holding the trigger, with the grip open, arms it and shows the left path only",
                 game.armed("left") and shown and not game.shown(game.trail["right"]))
    count, seen = game.frag_count(), game.projectiles()
    aim, camera = game.forward(game.controller["left"]), game.forward(game.camera)
    set_trigger("left", 0.0)
    velocity = check_throw(report, game, seen, count, aim, AIMED_MAX_FLAT_ANGLE, horizontal=True)
    if velocity:
        check_aimed_speed(report, velocity, aim)
        report.check("not along PlayerCamera", angle(velocity, camera) >= NOT_CAMERA_MIN_ANGLE, f"{angle(velocity, camera):.1f} deg apart")
    report.check("the path hides and the left hand is empty", not game.shown(game.trail["left"]) and game.held("left") is None)


def test_aimed_right(report, game, moves):
    report.begin("Aimed throw, right hand")
    ready(moves, "right")
    set_trigger("right", 1.0)
    shown = wait_for(lambda: game.shown(game.trail["right"]), bool, 3.0)
    report.check("holding the trigger shows the right path once armed", shown and not game.shown(game.trail["left"]))
    count, seen, aim = game.frag_count(), game.projectiles(), game.forward(game.controller["right"])
    set_trigger("right", 0.0)
    velocity = check_throw(report, game, seen, count, aim, AIMED_MAX_FLAT_ANGLE, horizontal=True)
    if velocity:
        check_aimed_speed(report, velocity, aim)
    report.check("the path hides", wait_for(lambda: game.shown(game.trail["right"]), lambda v: not v, 1.0) is False)


def test_mfd(report, game, moves):
    report.begin("The MFD lets go")
    take_from_slot(game, moves)
    count, mfd = game.frag_count(), Mfd()
    mfd.toggle()
    wait_for(mfd.is_open, bool, 3.0)
    empty = wait_for(lambda: game.held("left"), lambda held: held is None, 2.0) is None
    report.check("opening it lets go of the left explosive, nothing leaves the bag", empty and game.frag_count() == count)
    report.check("the slot and the hand mesh are hidden", not game.shown(game.slot_mesh) and not game.shown(game.left_mesh))
    mfd.toggle()
    wait_for(mfd.is_open, lambda is_open: not is_open, 3.0)
    report.check("closing it shows the slot again with the grenade's own material", wait_for(game.slot_normal, bool, 2.0),
                 f"{game.slot_material()}")
    report.check("the empty hand's mesh stays hidden", not game.shown(game.left_mesh))


def run(report, game, moves):
    steps = [test_start, test_take, test_put_back, test_put_back_at_slot, test_left_physical, test_right_physical]
    for step in steps:
        try:
            step(report, game, moves)
        except Exception as error:  # a failed step is a failed check; the next step still runs
            report.error(step.__name__, error)
    with ini_values({("explosives", "physical_grenade_throw"): "0"}, report):
        for step in (test_aimed_left, test_aimed_right):
            try:
                step(report, game, moves)
            except Exception as error:
                report.error(step.__name__, error)
    try:
        test_mfd(report, game, moves)
    except Exception as error:
        report.error("test_mfd", error)


def main():
    report = Report("Offhand explosives")
    simhost.send({"cmd": "release"})
    explosives.start_level()
    with mod_value(ATTACH_LERP, False):
        game = Explosives()
        moves = HandMoves(game.body)
        try:
            run(report, game, moves)
        finally:
            simhost.send({"cmd": "release"})
    print(f"\n{moves.poses} poses")
    sys.exit(report.summary())


if __name__ == "__main__":
    main()
