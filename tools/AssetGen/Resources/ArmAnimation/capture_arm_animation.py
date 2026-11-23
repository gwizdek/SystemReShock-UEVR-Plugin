"""Records the game's hand animations for the VR rig's hands.

Plays each animation on the pawn's arms, paused, and reads the right finger bones (and for the
grenade the prop bones) at the times the recording needs. Writes one JSON file per recording next
to this script. The ArmAnimation generator of AssetGen makes the VR rig's sequences from them
(see README.md in this folder):

- grenade_arm.json: the grenades' arm montage, at about 30 frames per second;
- mine_hold.json: the proximity mine's hold pose, the start of its idle. It also holds where the
  mine sits in the hand (PropRoot and RightHand in component space).

Needs the game running with UEVR and the UEVR MCP plugin, a save loaded in Citadel Station, the
frag grenade manager and the proximity mine manager in the inventory (a save that ever held both),
and the proximity mine equipped once since the game started, so that the game has loaded its idle.
The weapon in the hand is holstered for the recording and drawn again at the end.

The JSON files hold the game's own animation data, so they are not in git. Run this again on a
new machine before GenerateAssets.ps1 -Only ArmAnimation:

    python tools\\AssetGen\\Resources\\ArmAnimation\\capture_arm_animation.py
"""
import json
import math
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(REPO / ".claude" / "skills" / "player-character-control" / "scripts"))
import uevr  # noqa: E402

FRAME_RATE = 30
RTS_COMPONENT = 2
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
GRENADE_MANAGER = "WEAPON_FragGrenadeManager_C"
# The mine's idle, ready idle, arm and throw animations all hold the mine with the same fingers,
# and the mine sits at the same place in the hand. The idle's first frame is that pose; its
# fingers and the mine do not move. Prop1 to Prop8 stay closed, so they are not recorded.
MINE_IDLE = "/Game/Art/FirstPerson/Animations/ProximityMine/CH_Hacker_ProxMine_Idle.CH_Hacker_ProxMine_Idle"
# The arms' anim BP plays the weapon montages in this slot.
ARMS_SLOT = "DefaultSlot"
# The mine mesh follows the arms' PropRoot: its anim BP copies PropRoot from the arms.
HELD_PROP_BONE = "PropRoot"
HELD_PROP_HAND = "RightHand"


@dataclass
class Recording:
    """One JSON file: what to play on the arms and when to read the bones."""
    file_name: str
    animation: str
    # Starts the animation on the arms' anim instance; returns (montage address, length).
    start: Callable
    # The times to read, from the montage's length.
    times: Callable
    bones: list
    # True: also record where the held object sits in the hand (HELD_PROP_BONE, HELD_PROP_HAND).
    held_prop: bool = False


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


def loaded_object(path, class_name, hint):
    """An asset the game has loaded, by its object path."""
    results = uevr.get("/explorer/search", query=path.rsplit("/", 1)[1], limit=10)["results"]
    match = next((r for r in results if r.get("fullName") == f"{class_name} {path}"), None)
    if match is None:
        raise RuntimeError(f"{path} is not loaded; {hint}")
    return match["address"]


def arm_montage(manager):
    """The manager's arm montage, streamed in when the type was never equipped."""
    if address_of(uevr.field(manager, "CachedArmExplosiveMontage")) is None:
        call(manager, "StreamWeaponMontages")
        wait_until(lambda: address_of(uevr.field(manager, "CachedArmExplosiveMontage")) is not None,
                   STREAM_TIMEOUT_S, "the arm montage to stream in")
    return uevr.field(manager, "CachedArmExplosiveMontage")


def play_montage(anim, montage):
    length = call(anim, "Montage_Play", {"MontageToPlay": montage, "InPlayRate": 1.0})["result"]
    return montage, length


def play_sequence(anim, sequence):
    """Plays a sequence in the arms' montage slot, as the game plays its weapon montages."""
    args = {"Asset": sequence, "SlotNodeName": ARMS_SLOT, "BlendInTime": 0.0, "BlendOutTime": 0.0,
            "InPlayRate": 1.0, "LoopCount": 1, "BlendOutTriggerTime": -1.0, "InTimeToStartMontageAt": 0.0}
    montage = address_of(call(anim, "PlaySlotAnimationAsDynamicMontage", args)["result"])
    return montage, call(sequence, "GetPlayLength")["result"]


def frame_times(length):
    """Evenly spaced times from 0 to the montage's end, at about FRAME_RATE."""
    count = max(2, math.ceil(length * FRAME_RATE) + 1)
    return [length * i / (count - 1) for i in range(count)]


def pose_times(_length):
    """Two frames of the start, one frame apart: a pose for a Sequence Evaluator."""
    return [0.0, 1.0 / FRAME_RATE]


def grenade_arm():
    montage = arm_montage(inventory_object(GRENADE_MANAGER))
    return Recording("grenade_arm.json", montage["fullName"], lambda anim: play_montage(anim, montage["address"]),
                     frame_times, FINGER_BONES + PROP_BONES)


def mine_hold():
    sequence = loaded_object(MINE_IDLE, "AnimSequence", "equip the proximity mine once, then run this again")
    return Recording("mine_hold.json", MINE_IDLE, lambda anim: play_sequence(anim, sequence),
                     pose_times, FINGER_BONES, held_prop=True)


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


def read_bones(mesh, bones, space):
    operations = [{"type": "call_method", "address": mesh, "methodName": "GetSocketTransform",
                   "args": {"InSocketName": bone, "TransformSpace": space}} for bone in bones]
    replies = uevr.post("/explorer/batch", {"operations": operations})["results"]
    return [bone_transform(reply) for reply in replies]


def read_held_prop(mesh):
    prop, hand = read_bones(mesh, [HELD_PROP_BONE, HELD_PROP_HAND], RTS_COMPONENT)
    return {"bone": HELD_PROP_BONE, "hand": HELD_PROP_HAND, "boneComponent": prop, "handComponent": hand}


def read_frames(anim, mesh, montage, recording, times):
    """The bones at each time, and the held object at the first one when the recording wants it."""
    frames, held = [], None
    for position in times:
        call(anim, "Montage_SetPosition", {"Montage": montage, "NewPosition": position})
        time.sleep(POSE_WAIT_S)
        frames.append(read_bones(mesh, recording.bones, RTS_PARENT_BONE_SPACE))
        if recording.held_prop and held is None:
            held = read_held_prop(mesh)
    return frames, held


def record(anim, mesh, recording):
    montage, length = recording.start(anim)
    call(anim, "Montage_Pause", {"Montage": montage})
    try:
        time.sleep(BLEND_IN_WAIT_S)
        times = recording.times(length)
        frames, held = read_frames(anim, mesh, montage, recording, times)
        return times[-1], frames, held
    finally:
        call(anim, "Montage_Stop", {"InBlendOutTime": 0.2, "Montage": montage})


def write_recording(recording, length, frames, held):
    data = {
        "animation": recording.animation,
        "length": length,
        "frameRate": FRAME_RATE,
        "space": "parent bone",
        "bones": recording.bones,
        "frames": frames,
    }
    if held is not None:
        data["heldProp"] = held
    path = HERE / recording.file_name
    path.write_text(json.dumps(data, indent=1), encoding="utf-8", newline="\r\n")
    print(f"{recording.file_name}: {len(frames)} frames over {length:.3f} s, {len(recording.bones)} bones")


def capture_all(anim, mesh):
    for recording in (grenade_arm(), mine_hold()):
        length, frames, held = record(anim, mesh, recording)
        write_recording(recording, length, frames, held)


def main():
    pawn = uevr.player()["pawn"]["address"]
    inventory = address_of(uevr.field(pawn, "COMP_HackerInventory"))
    mesh = address_of(uevr.field(pawn, "Mesh"))
    anim = address_of(call(mesh, "GetAnimInstance")["result"])
    if inventory is None or mesh is None or anim is None:
        raise RuntimeError("No pawn with an inventory and arms; load a save in Citadel Station")
    holstered = holster(pawn, inventory)
    try:
        capture_all(anim, mesh)
    finally:
        if holstered:
            draw_again(pawn, inventory)


if __name__ == "__main__":
    main()
