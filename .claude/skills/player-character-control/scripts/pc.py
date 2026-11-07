"""Command line for controlling the player character. See ../SKILL.md.

  python pc.py pose                          pawn position and yaw
  python pc.py near DOOR [--radius 3000]     actors whose name contains DOOR, nearest first
  python pc.py map [--radius 800] [--step 50]  floor height map around the player
  python pc.py face 180                      turn until the pawn's yaw is 180
  python pc.py turn -45                      turn the body by -45 degrees
  python pc.py walk -264,1593 -264,1843      walk through waypoints (x,y in cm)
  python pc.py look 30 [--pitch -10]         set the head yaw/pitch relative to the body
  python pc.py press <actor> [--component BoxCollision] [--hand right] [--field HasBeenActivated]
  python pc.py shot <file.jpg>               desktop screenshot
"""
import argparse
import math
import os
import sys
from pathlib import Path

import hands
import navigation
import simhost
import uevr

LOG = Path(os.environ["APPDATA"]) / "UnrealVRMod" / "SystemReShock-Win64-Shipping" / "log.txt"


def cmd_pose(_):
    x, y, z, yaw = uevr.pawn_pose()
    print(f"pawn ({x:.0f}, {y:.0f}, {z:.0f}) yaw {yaw:.1f}  class {uevr.player()['pawn']['class']}")


def cmd_near(args):
    px, py, pz, _ = uevr.pawn_pose()
    rows = []
    for actor in uevr.actors(args.filter):
        try:
            x, y, z = uevr.location(actor["address"])
        except Exception:
            continue
        distance = math.hypot(x - px, y - py)
        if distance <= args.radius:
            rows.append((distance, math.degrees(math.atan2(y - py, x - px)), z - pz, actor, (x, y, z)))
    for distance, yaw, dz, actor, loc in sorted(rows, key=lambda r: r[0])[:args.limit]:
        print(f"{distance:6.0f} cm  yaw {yaw:7.1f}  dz {dz:6.0f}  {actor['class']}  {actor['name']}  "
              f"{actor['address']}  ({loc[0]:.0f}, {loc[1]:.0f}, {loc[2]:.0f})")


def cmd_map(args):
    print(navigation.height_map(args.radius, args.step))


def cmd_face(args):
    navigation.face(args.yaw)
    cmd_pose(args)


def cmd_turn(args):
    simhost.turn(args.degrees)
    cmd_pose(args)


def cmd_walk(args):
    waypoints = [tuple(float(v) for v in point.split(",")) for point in args.waypoints]
    ok = navigation.walk(waypoints)
    cmd_pose(args)
    return 0 if ok else 1


def cmd_look(args):
    print(simhost.send({"cmd": "head", "rotation": [args.yaw, args.pitch, 0]}))


def field_changed(actor, name):
    before = bool(uevr.field(actor, name))
    print(f"{name} before: {before}")
    return lambda: bool(uevr.field(actor, name)) != before


def log_line_added(text):
    """The VR body logs '[Blueprint] [info] Tried Interacting with:  <actor name>' on a finger press."""
    start = LOG.stat().st_size
    def added():
        with open(LOG, "rb") as log:
            log.seek(start)
            return text.encode() in log.read()
    return added


def cmd_press(args):
    component = uevr.field_address(args.actor, args.component)
    target = uevr.location(component, component=True)
    print(f"target {args.component} at ({target[0]:.1f}, {target[1]:.1f}, {target[2]:.1f})")
    if args.field:
        done = field_changed(args.actor, args.field)
    else:
        full_name = uevr.get("/explorer/object", address=args.actor)["fullName"]
        done = log_line_added("Tried Interacting with:  " + full_name.split(".")[-1])
    tip = hands.press(args.hand, target, done, gap_cm=args.gap)
    print("press registered at fingertip " + str(tuple(round(v, 1) for v in tip)) if tip else "no press registered")
    return 0 if tip else 1


def cmd_shot(args):
    uevr.screenshot(args.file)
    print("saved " + args.file)


def parser():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="command", required=True)
    sub.add_parser("pose").set_defaults(run=cmd_pose)
    near = sub.add_parser("near")
    near.add_argument("filter")
    near.add_argument("--radius", type=float, default=3000)
    near.add_argument("--limit", type=int, default=20)
    near.set_defaults(run=cmd_near)
    height = sub.add_parser("map")
    height.add_argument("--radius", type=int, default=800)
    height.add_argument("--step", type=int, default=50)
    height.set_defaults(run=cmd_map)
    face = sub.add_parser("face")
    face.add_argument("yaw", type=float)
    face.set_defaults(run=cmd_face)
    turn = sub.add_parser("turn")
    turn.add_argument("degrees", type=float)
    turn.set_defaults(run=cmd_turn)
    walk = sub.add_parser("walk")
    walk.add_argument("waypoints", nargs="+")
    walk.set_defaults(run=cmd_walk)
    look = sub.add_parser("look")
    look.add_argument("yaw", type=float)
    look.add_argument("--pitch", type=float, default=0)
    look.set_defaults(run=cmd_look)
    press = sub.add_parser("press")
    press.add_argument("actor")
    press.add_argument("--component", default="BoxCollision")
    press.add_argument("--hand", default="right", choices=["left", "right"])
    press.add_argument("--field", default=None, help="bool field of the actor that changes on a press")
    press.add_argument("--gap", type=float, default=10.0, help="start this many cm in front of the target")
    press.set_defaults(run=cmd_press)
    shot = sub.add_parser("shot")
    shot.add_argument("file")
    shot.set_defaults(run=cmd_shot)
    return p


def main():
    args = parser().parse_args()
    return args.run(args) or 0


if __name__ == "__main__":
    sys.exit(main())
