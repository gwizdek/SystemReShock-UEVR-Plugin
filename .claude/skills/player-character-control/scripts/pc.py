"""Command line for controlling the player character. See ../SKILL.md.

  python pc.py pose                          pawn position and yaw
  python pc.py near DOOR [--radius 3000]     actors whose name contains DOOR, nearest first
  python pc.py map [--radius 800] [--step 50]  floor height map around the player
  python pc.py face 180                      turn until the pawn's yaw is 180
  python pc.py turn -45                      turn the body by -45 degrees
  python pc.py walk -264,1593 -264,1843      walk through waypoints (x,y in cm)
  python pc.py goto -831 1917 [0]            walk a path planned by the game's navigation
  python pc.py look 30 [--pitch -10]         set the head yaw/pitch relative to the body
  python pc.py aim <actor | x y z>           point the right-hand weapon at an actor or a point
  python pc.py shoot <actor> [--max-shots 10]  shoot until the actor's IsAlive is false
  python pc.py interact                      what the B button does (the simulator has no B)
  python pc.py select [slot | item]          list hotbar slots, or select one through the VR item selector
  python pc.py give <item> [count]           add items to the inventory (part of the class name)
  python pc.py god on|off|status             god mode (health locked); a save load clears it
  python pc.py press <actor> [--component BoxCollision] [--hand right] [--field HasBeenActivated]
  python pc.py shot <file.jpg>               desktop screenshot
"""
import argparse
import math
import os
import sys
import time
from pathlib import Path

import combat
import hands
import items
import navigation
import pathing
import selector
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


def cmd_goto(args):
    z = args.z if args.z is not None else uevr.pawn_pose()[2] - 82
    try:
        ok = pathing.goto((args.x, args.y, z))
    except RuntimeError as error:
        print(f"{error}: a closed door or a wall may be in the way")
        ok = False
    cmd_pose(args)
    return 0 if ok else 1


def target_point(values):
    """An actor address (0x...) or x y z in cm."""
    if len(values) == 1 and values[0].startswith("0x"):
        return uevr.location(values[0])
    if len(values) != 3:
        raise SystemExit("aim needs an actor address or x y z")
    return tuple(float(v) for v in values)


def cmd_aim(args):
    if uevr.ensure_unpaused():
        time.sleep(0.5)
    target = target_point(args.target)
    combat.face(target)
    error = combat.aim_at(target)
    hit = combat.ray_hit()
    print(f"aim error yaw {error[0]:.1f} pitch {error[1]:.1f}; ray hits "
          f"{hit['fullName'].split('.')[-1] if hit else 'nothing'}")


def cmd_shoot(args):
    return 0 if combat.shoot(args.actor, max_shots=args.max_shots) else 1


def cmd_interact(_):
    hit = combat.ray_hit()
    print(f"interact; ray hits {hit['fullName'].split('.')[-1] if hit else 'nothing'}")
    combat.interact()


def cmd_select(args):
    if args.item is None:
        for index, _, item in selector.slots():
            print(f"{index}: {selector.item_name(item)}")
        return 0
    if not selector.select(args.item):
        return 1
    weapon = uevr.field(combat.inventory(), "CurrentEquippedWeapon")
    print(f"equipped weapon: {selector.item_name(weapon) if weapon else 'none'}")
    return 0


def cmd_give(args):
    try:
        name, before, after = items.give(args.item, args.count)
    except RuntimeError as error:
        print(error)
        return 1
    print(f"{name}: {before} -> {after}")
    return 0


def cmd_god(args):
    locked = uevr.health_locked() if args.state == "status" else uevr.set_god_mode(args.state == "on")
    print(f"god mode {'on' if locked else 'off'}")
    return 0 if args.state == "status" or locked == (args.state == "on") else 1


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
    goto = sub.add_parser("goto")
    goto.add_argument("x", type=float)
    goto.add_argument("y", type=float)
    goto.add_argument("z", type=float, nargs="?", default=None, help="default: the player's floor")
    goto.set_defaults(run=cmd_goto)
    look = sub.add_parser("look")
    look.add_argument("yaw", type=float)
    look.add_argument("--pitch", type=float, default=0)
    look.set_defaults(run=cmd_look)
    aim = sub.add_parser("aim")
    aim.add_argument("target", nargs="+", help="actor address (0x...) or x y z in cm")
    aim.set_defaults(run=cmd_aim)
    shoot = sub.add_parser("shoot")
    shoot.add_argument("actor")
    shoot.add_argument("--max-shots", type=int, default=10)
    shoot.set_defaults(run=cmd_shoot)
    sub.add_parser("interact").set_defaults(run=cmd_interact)
    select = sub.add_parser("select")
    select.add_argument("item", nargs="?", help="slot number or part of the item name; none lists the slots")
    select.set_defaults(run=cmd_select)
    give = sub.add_parser("give")
    give.add_argument("item", help="part of the item class name, e.g. FragGrenade")
    give.add_argument("count", type=int, nargs="?", default=1)
    give.set_defaults(run=cmd_give)
    god = sub.add_parser("god")
    god.add_argument("state", choices=["on", "off", "status"])
    god.set_defaults(run=cmd_god)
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
