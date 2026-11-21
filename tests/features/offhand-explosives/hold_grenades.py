"""Puts a frag grenade in each hand and holds both hands in front of the face, for looking at the
offhand explosives in the VR mirror or in screenshots. A setup helper, not a test.

The test save test-save_offhand-explosives (Save 45, Citadel Station) has the frag grenade
equipped in the right hand. The game does not save the left hand's grenade (VR body state) or
the hand poses (simulator state), so the script does these:

1. loads the test save, unless --no-load is given (then it uses the running level);
2. waits for the frag grenade in the right hand;
3. moves the left controller onto the hip slot socket (ExplosiveSlotSocket of
   _BP_VRBody.VRBodyMesh) and holds the grip, which takes the slot explosive into the left hand.
   Letting go of the grip drops it, so the grip stays held until the simulator's `release`;
4. poses both hands at eye level, 30 cm apart: --pose front shows the grenades' bands, --pose
   tops turns their top lights toward the camera.

Needs: the game running with UEVR and the UEVR MCP plugin, tools/WmrSimHost running (`run 0`).
See .claude/rules/automatic-tests.md.

    python tests\\features\\offhand-explosives\\hold_grenades.py [--no-load] [--pose front|tops]
"""
import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "test-scripts"))

import game_session  # noqa: E402
import test_saves  # noqa: E402
from game_api import class_name, simhost, uevr  # noqa: E402
from inventory import equipped_weapon, settled_equipped_weapon  # noqa: E402
from waits import wait_until  # noqa: E402

import hands  # noqa: E402  (player-character-control skill, on the path through game_api)
import selector  # noqa: E402

FEATURE = "offhand-explosives"
SOURCE_SAVE = "Save 45"
GRENADE = "WEAPON_FragGrenadeManager_C"
SLOT_SOCKET = "ExplosiveSlotSocket"
SLOT_REACH_CM = 10.0
# Simulated controller positions (meters, body frame) that put the hands at camera height.
POSES = {
    "front": {"left": ([-0.15, 1.62, -0.45], [-10, 0, 0]), "right": ([0.15, 1.62, -0.45], [10, 0, 0])},
    "tops": {"left": ([-0.15, 1.62, -0.45], [-10, 90, -45]), "right": ([0.15, 1.62, -0.45], [10, 90, 45])},
}


def equip_grenade():
    """Selects the frag grenade through the VR item selector, the way a player does."""
    if not selector.select("frag", log=lambda _: None):
        raise RuntimeError("the item selector did not select the frag grenade")
    wait_until(equipped_weapon, lambda weapon: weapon == GRENADE, timeout_s=5.0)


def load_level():
    """The test save, created from SOURCE_SAVE with the grenade equipped when it is missing."""
    save = test_saves.ensure(FEATURE, SOURCE_SAVE, prepare=equip_grenade)
    game_session.start_level(save)


def left_held_explosive():
    handler = uevr.field_address(uevr.vr_body(), "ExplosivesHandlerLeft")
    return class_name(uevr.field(handler, "HeldExplosive"))


def reach_slot(body):
    """Moves the left controller onto the hip slot socket. Returns True when the hand reaches it."""
    socket = uevr.call(uevr.field_address(body, "VRBodyMesh"), "GetSocketLocation", {"InSocketName": SLOT_SOCKET})
    controller = uevr.field_address(body, "MotionControllerLeft")
    start, columns = hands.calibrate("left", controller)
    here = uevr.location(controller, component=True)
    move = hands.world_to_sim(columns, [socket[axis] - here[i] for i, axis in enumerate("xyz")])
    simhost.set_hand_position("left", [start[i] + move[i] for i in range(3)])
    hand = uevr.field_address(body, "HandInteractionLeft")
    reaching = lambda: uevr.call(hand, "IsReachingSocket", {"InTogglerName": SLOT_SOCKET, "InRange": SLOT_REACH_CM})
    try:
        wait_until(reaching, bool, timeout_s=2.0)
    except TimeoutError:
        return False
    return True


def take_left_grenade():
    """Takes the slot explosive into the left hand with the grip, which stays held."""
    if left_held_explosive() == GRENADE:
        return
    simhost.send({"cmd": "button", "hand": "left", "button": "grip", "down": False})
    if not reach_slot(uevr.vr_body()):
        raise RuntimeError("the left hand does not reach the hip slot")
    simhost.send({"cmd": "button", "hand": "left", "button": "grip", "down": True})
    wait_until(left_held_explosive, lambda held: held == GRENADE, timeout_s=3.0)


def set_pose(name):
    for hand, (position, rotation) in POSES[name].items():
        simhost.send({"cmd": "pose", "hand": hand, "position": position, "rotation": rotation})


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--no-load", action="store_true", help="use the running level")
    parser.add_argument("--pose", choices=sorted(POSES), default="front")
    args = parser.parse_args()
    start = time.perf_counter()
    if not args.no_load:
        load_level()
    uevr.ensure_unpaused()
    if settled_equipped_weapon() != GRENADE:
        equip_grenade()
    take_left_grenade()
    set_pose(args.pose)
    print(f"right: {equipped_weapon()}, left: {left_held_explosive()}, pose: {args.pose}, "
          f"{time.perf_counter() - start:.1f} s")


if __name__ == "__main__":
    main()
