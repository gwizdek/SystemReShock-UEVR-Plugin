"""The offhand explosives in the running game, for test_offhand_explosives.py and hold_grenades.py:
what each hand holds and arms, the body slot, the throw paths, the frag count and the thrown
projectiles, and the setup steps both scripts share.
"""
import math
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "test-scripts"))

import game_session  # noqa: E402
import test_saves  # noqa: E402
from game_api import class_name, out, pawn, simhost, uevr  # noqa: E402
from inventory import equipped_weapon  # noqa: E402
from waits import wait_until  # noqa: E402

import selector  # noqa: E402  (player-character-control skill, on the path through game_api)

FEATURE = "offhand-explosives"
SOURCE_SAVE = "Save 45"
FRAG = "WEAPON_FragGrenadeManager_C"
PROJECTILE = "FragGrenadeProjectile"
SLOT_SOCKET = "ExplosiveSlotSocket"
# The slot's material while the left hand holds an explosive, and the frag grenade's own material.
PLACEHOLDER_MATERIAL = "MI_ExplosiveSlotPlaceholder"
FRAG_MATERIAL = "Grenades_Mat"
CATEGORY_GRENADE = 3
HANDS = ("left", "right")
# A button state must stay at least one input frame for the plugin to see the press.
GRIP_FRAME_S = 0.05
# A grip release at the slot puts the held explosive back, so after taking it the hand leaves the
# slot before it opens: this far, in meters, up and forward in the simulated body's frame.
AWAY_FROM_SLOT_M = (0.0, 0.25, -0.15)


def equip_frag():
    """Selects the frag grenade through the VR item selector, the way a player does."""
    if not selector.select("frag", log=lambda _: None):
        raise RuntimeError("the item selector did not select the frag grenade")
    wait_until(equipped_weapon, lambda weapon: weapon == FRAG, timeout_s=5.0)


def start_level():
    """The test save, created from SOURCE_SAVE with the frag grenade equipped when it is missing."""
    game_session.start_level(test_saves.ensure(FEATURE, SOURCE_SAVE, prepare=equip_frag))


def set_grip(hand, down):
    simhost.send({"cmd": "button", "hand": hand, "button": "grip", "down": down})


def set_trigger(hand, value):
    simhost.send({"cmd": "analog", "hand": hand, "button": "trigger", "value": value})


def click_grip(hand):
    set_grip(hand, True)
    time.sleep(GRIP_FRAME_S)
    set_grip(hand, False)


def leave_slot(moves, hand):
    """Moves the hand AWAY_FROM_SLOT_M from where it is, in one pose."""
    here = moves.location(hand)
    moves.pose(hand, [p + d for p, d in zip(simhost.hand_position(hand), AWAY_FROM_SLOT_M)])
    moves.settle(hand, here)


def take_from_slot(game, moves, hand="left", open_grip=True):
    """The hand's grip at the hip slot, with the hand moved there in one pose (hand_moves.py).
    Unless open_grip is False, the hand then leaves the slot and the grip opens; the hand keeps
    the explosive. Returns how far the hand's controller stayed from the slot socket."""
    set_grip(hand, False)
    distance = moves.reach(hand, game.slot_location(), tolerance_cm=2.0)
    set_grip(hand, True)
    try:
        wait_until(lambda: game.held(hand), bool, timeout_s=2.0)
    except TimeoutError:
        pass
    if open_grip:
        leave_slot(moves, hand)
        set_grip(hand, False)
    return distance


def put_back(game, moves, hand="left"):
    """A grip press and release in the backpack zone over the hand's shoulder, which puts an
    unarmed explosive back. Returns how far the controller stayed from the backpack socket and
    whether the hand interaction saw the hand in the zone."""
    distance = moves.reach(hand, game.backpack_location(hand), tolerance_cm=2.0)
    reaching = game.reaching_backpack(hand)
    click_grip(hand)
    return distance, reaching


def put_back_at_slot(game, moves, hand="left"):
    """A grip press and release at the hip slot, which puts the held explosive back. Returns how
    far the controller stayed from the slot socket."""
    distance = moves.reach(hand, game.slot_location(), tolerance_cm=2.0)
    click_grip(hand)
    return distance


def angle(a, b):
    """Degrees between two vectors."""
    dot = sum(x * y for x, y in zip(a, b))
    return math.degrees(math.acos(max(-1.0, min(1.0, dot / (math.hypot(*a) * math.hypot(*b))))))


def _vec(value):
    return value["x"], value["y"], value["z"]


class Explosives:
    """Reads the VR body's and the pawn's state for the offhand explosives."""

    def __init__(self):
        self.body = uevr.vr_body()
        self.pawn = pawn()
        self.inventory = uevr.field_address(self.pawn, "COMP_HackerInventory")
        self.camera = uevr.field_address(self.pawn, "PlayerCamera")
        self.rig = uevr.field_address(self.body, "VRBodyMesh")
        self.slot_mesh = uevr.field_address(self.body, "ExplosiveSlotMesh")
        self.left_mesh = uevr.field_address(self.body, "HeldExplosiveMeshLeft")
        self.handler = {h: uevr.field_address(self.body, f"ExplosivesHandler{h.title()}") for h in HANDS}
        self.interaction = {h: uevr.field_address(self.body, f"HandInteraction{h.title()}") for h in HANDS}
        self.trail = {h: uevr.field_address(self.body, f"ExplosiveProjectileTrace{h.title()}") for h in HANDS}
        self.controller = {h: uevr.field_address(self.body, f"MotionController{h.title()}") for h in HANDS}
        self.frag_manager = None

    def held(self, hand):
        """Class name of the explosive the hand's explosives handler holds, or None."""
        return class_name(uevr.field(self.handler[hand], "HeldExplosive"))

    def armed(self, hand):
        return bool(uevr.field(self.handler[hand], "bHeldExplosiveArmed"))

    def category(self, hand):
        return uevr.field(self.interaction[hand], "HeldItemCategory")

    def equipped(self):
        return class_name(uevr.field(self.inventory, "CurrentEquippedWeapon"))

    def equipped_armed(self):
        weapon = uevr.field(self.inventory, "CurrentEquippedWeapon")
        return weapon is not None and uevr.field(weapon["address"], "ArmTimestamp") > 0

    def remember_frag_manager(self):
        """The equipped frag grenade manager; the inventory keeps it also while it is not equipped,
        for example while the right hand's throw montage runs."""
        self.frag_manager = uevr.field_address(self.inventory, "CurrentEquippedWeapon")

    def frag_count(self):
        return out(self.frag_manager, "GetTotalConsumableItemCount")["Result"]

    def shown(self, component):
        """True when the component is drawn: visible, not hidden in game, its actor not hidden."""
        owner = uevr.call(component, "GetOwner")
        owner_hidden = owner is not None and uevr.field(owner["address"], "bHidden")
        return bool(uevr.field(component, "bVisible")) and not uevr.field(component, "bHiddenInGame") and not owner_hidden

    def slot_material(self):
        """Name of the slot mesh's first material: the placeholder while the left hand holds an
        explosive, the explosive's own material otherwise."""
        material = uevr.call(self.slot_mesh, "GetMaterial", {"ElementIndex": 0})
        return material["fullName"].rsplit(".", 1)[-1] if material else None

    def slot_normal(self):
        """The slot shows the frag grenade with its own material."""
        return self.shown(self.slot_mesh) and self.slot_material() == FRAG_MATERIAL

    def slot_location(self):
        return _vec(uevr.call(self.rig, "GetSocketLocation", {"InSocketName": SLOT_SOCKET}))

    def backpack_location(self, hand):
        """The backpack socket over the hand's shoulder; HIC's ComputeIsReachingBackpack measures
        the motion controller's distance to it."""
        socket = f"{hand.title()}ShoulderBackpackSocket"
        return _vec(uevr.call(self.rig, "GetSocketLocation", {"InSocketName": socket}))

    def reaching_backpack(self, hand):
        return bool(uevr.field(self.interaction[hand], "IsReachingBackpack"))

    def projectiles(self):
        return {actor["address"] for actor in uevr.actors(PROJECTILE)}

    def velocity(self, projectile):
        """The projectile's physics body velocity; the actor's own GetVelocity stays 0, because
        its root is not the simulated body."""
        body = out(projectile, "GetExplosivePhysicsComponent")["PhysicsComponent"]["address"]
        return _vec(uevr.call(body, "GetPhysicsLinearVelocity", {"BoneName": "None"}))

    def forward(self, component):
        return _vec(uevr.call(component, "GetForwardVector"))
