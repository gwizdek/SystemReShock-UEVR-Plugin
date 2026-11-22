"""Puts a frag grenade in each hand and holds both hands in front of the face, for looking at the
offhand explosives in the VR mirror or in screenshots. A setup helper, not a test.

The test save test-save_offhand-explosives (Save 45, Citadel Station) has the frag grenade
equipped in the right hand. The game does not save the left hand's grenade (VR body state) or
the hand poses (simulator state), so the script does these:

1. loads the test save, unless --no-load is given (then it uses the running level);
2. waits for the frag grenade in the right hand;
3. moves the left controller onto the hip slot socket (ExplosiveSlotSocket of
   _BP_VRBody.VRBodyMesh) in one pose and presses the grip, which takes the slot explosive into
   the left hand. The hand leaves the slot before the grip opens (a release at the slot puts it
   back) and keeps it;
4. poses both hands at eye level, 30 cm apart: --pose front shows the grenades' bands, --pose
   tops turns their top lights toward the camera.

Needs: the game running with UEVR and the UEVR MCP plugin, tools/WmrSimHost running (`run 0`).
See .claude/rules/automatic-tests.md.

    python tests\\features\\offhand-explosives\\hold_grenades.py [--no-load] [--pose front|tops]
"""
import argparse
import time

import explosives
from explosives import FRAG, Explosives, take_from_slot
from game_api import uevr
from hand_moves import HandMoves
from inventory import equipped_weapon, settled_equipped_weapon
from uevr_settings import ATTACH_LERP, mod_value

# Simulated controller positions (meters, body frame) that put the hands at camera height.
POSES = {
    "front": {"left": ([-0.15, 1.62, -0.45], [-10, 0, 0]), "right": ([0.15, 1.62, -0.45], [10, 0, 0])},
    "tops": {"left": ([-0.15, 1.62, -0.45], [-10, 90, -45]), "right": ([0.15, 1.62, -0.45], [10, 90, 45])},
}


def hold_grenades(pose):
    """Takes the slot grenade into the left hand unless it holds one, then sets the pose."""
    game = Explosives()
    # Without the lerp a pose reaches the game in one frame; the poses stay after it is restored.
    with mod_value(ATTACH_LERP, False):
        moves = HandMoves(game.body)
        if game.held("left") != FRAG:
            moves.calibrate("left")
            take_from_slot(game, moves)
        for hand, (position, rotation) in POSES[pose].items():
            moves.pose(hand, position, rotation)
    return game


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--no-load", action="store_true", help="use the running level")
    parser.add_argument("--pose", choices=sorted(POSES), default="front")
    args = parser.parse_args()
    start = time.perf_counter()
    if not args.no_load:
        explosives.start_level()
    uevr.ensure_unpaused()
    if settled_equipped_weapon() != FRAG:
        explosives.equip_frag()
    game = hold_grenades(args.pose)
    print(f"right: {equipped_weapon()}, left: {game.held('left')}, pose: {args.pose}, "
          f"{time.perf_counter() - start:.1f} s")


if __name__ == "__main__":
    main()
