"""Records the game's grenade arm animation for the explosive in the left hand.

Plays the grenades' arm montage on the pawn's arms, paused, and reads the right finger bones and
the prop bones at about 30 frames per second. Writes the JSON file next to this script. The
ArmAnimation generator of AssetGen mirrors the finger tracks onto the left hand (see README.md
in this folder).

Needs the game running with UEVR and the UEVR MCP plugin, a save loaded in Citadel Station, and
the frag grenade manager in the inventory (a save that ever held a frag grenade).
The weapon in the hand is holstered for the recording and drawn again at the end.

The JSON files hold the game's own animation data, so they are not in git. Run this again on a
new machine before GenerateAssets.ps1 -Only ArmAnimation:

    python tools\\AssetGen\\Resources\\ArmAnimation\\capture_arm_animation.py
"""
import json
import math
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(REPO / ".claude" / "skills" / "player-character-control" / "scripts"))
import uevr  # noqa: E402

FRAME_RATE = 30
RTS_PARENT_BONE_SPACE = 3
# A paused montage blends in while the game ticks; then it is fully applied.
BLEND_IN_WAIT_S = 0.6
# After Montage_SetPosition the arms show the new pose from their next update on.
POSE_WAIT_S = 0.08
HOLSTER_TIMEOUT_S = 4.0
STREAM_TIMEOUT_S = 5.0

FINGERS = ("Thumb", "Index", "Middle", "Ring", "Pinky")
FINGER_BONES = [bone for finger in FINGERS
                for bone in [f"RightInHand{finger}"] + [f"RightHand{finger}{i}" for i in (1, 2, 3)]]
# ANIMBP_FragGrenade and ANIMBP_ProximityMine copy Prop1 to Prop8 from their source mesh.
PROP_BONES = [f"Prop{i}" for i in range(1, 9)]

# The three grenades share one arm montage. The proximity mine's arm montage
# (CH_Hacker_ProxMine_Ready_Montage) moves only the arms, not the fingers or Prop1 to Prop8, so
# the VR hands show nothing of it and there is nothing to record.
RECORDINGS = (
    ("grenade_arm.json", "WEAPON_FragGrenadeManager_C"),
)


def call(address, method, args=None):
    return uevr.post("/explorer/method", {"address": address, "methodName": method, "args": args or {}})


def address_of(value):
    return value["address"] if isinstance(value, dict) else None


def wait_until(predicate, timeout_s, what):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return
        time.sleep(0.1)
    raise RuntimeError(f"Timed out waiting for {what}")


def inventory_object(class_name):
    results = uevr.get("/explorer/search", query=f"COMP_HackerInventory.{class_name}", limit=5)["results"]
    match = next((r for r in results if r["className"] == class_name), None)
    if match is None:
        raise RuntimeError(f"No {class_name} in the inventory; load a save that holds it")
    return match["address"]


def arm_montage(manager):
    """The manager's arm montage, streamed in when the type was never equipped."""
    if address_of(uevr.field(manager, "CachedArmExplosiveMontage")) is None:
        call(manager, "StreamWeaponMontages")
        wait_until(lambda: address_of(uevr.field(manager, "CachedArmExplosiveMontage")) is not None,
                   STREAM_TIMEOUT_S, "the arm montage to stream in")
    return uevr.field(manager, "CachedArmExplosiveMontage")


def weapon_mesh_shown(pawn):
    mesh = address_of(uevr.field(pawn, "WeaponMesh"))
    return mesh is not None and address_of(uevr.field(mesh, "SkeletalMesh")) is not None


def toggle_weapon(pawn, inventory, shown):
    call(inventory, "ToggleWeaponEquipState")
    wait_until(lambda: weapon_mesh_shown(pawn) == shown, HOLSTER_TIMEOUT_S, "the weapon to change state")


def holster(pawn, inventory):
    """Holsters the drawn weapon. False when none is drawn."""
    if address_of(uevr.field(inventory, "CurrentEquippedWeapon")) is None or not weapon_mesh_shown(pawn):
        return False
    toggle_weapon(pawn, inventory, shown=False)
    return True


def draw_again(pawn, inventory):
    """Draws the weapon that holster() put away. Holstering clears CurrentEquippedWeapon; the
    toggle equips PreviousEquippedWeapon again."""
    toggle_weapon(pawn, inventory, shown=True)


def bone_transform(reply):
    value = reply["result"]
    rotation, translation, scale = value["Rotation"], value["Translation"], value["Scale3D"]
    return {
        "t": [translation["x"], translation["y"], translation["z"]],
        "r": [rotation["X"], rotation["Y"], rotation["Z"], rotation["W"]],
        "s": [scale["x"], scale["y"], scale["z"]],
    }


def read_frame(mesh, bones):
    operations = [{"type": "call_method", "address": mesh, "methodName": "GetSocketTransform",
                   "args": {"InSocketName": bone, "TransformSpace": RTS_PARENT_BONE_SPACE}} for bone in bones]
    replies = uevr.post("/explorer/batch", {"operations": operations})["results"]
    return [bone_transform(reply) for reply in replies]


def frame_times(length):
    """Evenly spaced times from 0 to the montage's end, at about FRAME_RATE."""
    count = max(2, math.ceil(length * FRAME_RATE) + 1)
    return [length * i / (count - 1) for i in range(count)]


def record(anim, mesh, montage, bones):
    length = call(anim, "Montage_Play", {"MontageToPlay": montage, "InPlayRate": 1.0})["result"]
    call(anim, "Montage_Pause", {"Montage": montage})
    try:
        time.sleep(BLEND_IN_WAIT_S)
        frames = []
        for position in frame_times(length):
            call(anim, "Montage_SetPosition", {"Montage": montage, "NewPosition": position})
            time.sleep(POSE_WAIT_S)
            frames.append(read_frame(mesh, bones))
        return length, frames
    finally:
        call(anim, "Montage_Stop", {"InBlendOutTime": 0.2, "Montage": montage})


def write_recording(file_name, montage, length, bones, frames):
    data = {
        "montage": montage["fullName"],
        "length": length,
        "frameRate": FRAME_RATE,
        "space": "parent bone",
        "bones": bones,
        "frames": frames,
    }
    path = HERE / file_name
    path.write_text(json.dumps(data, indent=1), encoding="utf-8", newline="\r\n")
    print(f"{file_name}: {len(frames)} frames over {length:.3f} s, {len(bones)} bones")


def capture_all(pawn, anim, mesh):
    bones = FINGER_BONES + PROP_BONES
    for file_name, manager_class in RECORDINGS:
        montage = arm_montage(inventory_object(manager_class))
        length, frames = record(anim, mesh, montage["address"], bones)
        write_recording(file_name, montage, length, bones, frames)


def main():
    pawn = uevr.player()["pawn"]["address"]
    inventory = address_of(uevr.field(pawn, "COMP_HackerInventory"))
    mesh = address_of(uevr.field(pawn, "Mesh"))
    anim = address_of(call(mesh, "GetAnimInstance")["result"])
    if inventory is None or mesh is None or anim is None:
        raise RuntimeError("No pawn with an inventory and arms; load a save in Citadel Station")
    holstered = holster(pawn, inventory)
    try:
        capture_all(pawn, anim, mesh)
    finally:
        if holstered:
            draw_again(pawn, inventory)


if __name__ == "__main__":
    main()
