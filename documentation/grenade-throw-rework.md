# Grenade Throw Rework: Plan

This is a plan, not a description of the current code. It lists what to change in the physical
grenade throw (branch `physical-throw`, commit 94cce06). The current code and its behaviour are
described in `grenades.md`. Delete this file when the rework is done.

## Why

The current throw has too many features to tune and test at once. We remove features first, start
from a simple throw, and add back only what a test shows is needed.

## What to keep

All code that tells us more about the controllers. We will use it later.

- `controller_tracking.*`: the runtime's tracking state for each hand.
- `openxr_locate_hook.*`, `openxr_runtime_module.*`, `openxr_minimal.hpp`: the `xrLocateSpace`
  hook that gives that state.
- The "Controller tracking" part of the plugin window.
- The hot loader change that removes inline hooks before a swap (c18de60).
- `virtual_call.*`: calls the most derived Blueprint function. Not specific to the throw.
- The launch speed: linear or quadratic mode, both capped by `max_speed`.
- `vr_hand.hpp`.

To decide while removing:

- `vr_hand_spin.*`: the controller's orientation and angular velocity are controller state. The
  spin lead that used them is removed, so nothing calls this code now.
- `vr_throwable_body_clearance.*`: lets the grenade pass through the player's own body for
  0.3 s. It works around the collision setup: `VRBodyMesh` has the object type
  `PickupPhysicsBody` with `QueryAndPhysics`, and the grenade capsule blocks that channel. Later:
  fix the collision setup instead (for example a body object type or profile that projectiles
  ignore) and remove this class. Until then it stays as it is.

## What to remove

Candidates. Check each with the user before removing it.

- Moving the spawn point out of a wall (`clear_of_walls`). The trace stays; see item 3 below.
- The explosion in the hand and the health loss (`explode_in_hand`, `take_health`). See item 5.

Done: the smoothed throw vector, its sample checks, the vector kept from before a tracking loss,
the spin lead and the lost tracking toss are removed. The throw now uses the hand's velocity over
the last tick at the moment the grip opens (`VRHandMotion::velocity`).

Idea for later: OpenXR can return a space's velocity with `XrSpaceVelocity` in the `next` chain of
`xrLocateSpace`. If UEVR asks for it, the hook can record the runtime's own controller velocity.

## Items

1. **Walking.** The pawn's own movement must add to the release speed only a little. Now the
   whole world velocity of the hand goes through the speed curve, so a player who walks and
   holds the hand still throws at full speed. Measure the hand's velocity relative to the pawn,
   scale that, and add a small part of the pawn's velocity.
2. **Arm earlier.** Check whether the plugin can arm the grenade itself instead of waiting for
   the `armexplosive` notify of `ArmExplosiveMontage`. The notify reaches
   `ReceiveAnimationMessage`, which calls `TryArmExplosive`. Calling one of these directly could
   arm at once. A test with the UEVR MCP tools already showed that `TryArmExplosive()` on the
   grenade manager arms without the arm montage (`grenades.md`, "Release path tested in the
   game"). This also fixes the spawn point: a release during arming now throws later, from
   where the hand is then, not from where it let go.
3. **Hand in a wall.** The real hand can reach through level geometry. Now the plugin traces
   from the pawn's centre to the hand and, on a hit, spawns the grenade 8 units in front of the
   wall. Instead, a hand in a wall must not arm or throw at all:
   - Use the generic reach check below with the hand as the target. The path starts at the
     head, not at the pawn's centre, so a hand raised over low cover is not blocked.
   - While the trace is blocked, the trigger does not arm and a grip release does not throw.
   - When the trace becomes blocked while the grenade is armed, the grenade is disarmed.
     To check: can the game disarm a handheld explosive (stop the fuse, put the item back as
     not armed, end the ready idle), and with which function?
4. **Conflicts while armed.** The pause menu is believed to pause the game (to confirm). While a
   grenade is armed, turn off the mechanics that can conflict with the throw, for example the
   MFD and the VR item selector.
5. **Explosion in the hand.** Dropped for now.

## Generic reach check

The wall check is a feature of its own, not part of the throw. It answers one question: is the
straight path from the head (the VR body's `HMDComponent`) to a target point free of world
geometry? Starting at the head, a hand or item raised over low cover is not blocked. Planned as
one class, `VRReach` (`vr_reach.*`):

- Once per tick it checks both hands. Other targets are checked on request, with
  options for the trace radius, the channel and the actors to ignore. It returns whether the
  path is blocked, where, and by which actor.
- Default trace: the Camera channel with a small sphere, like the game's own obstruction trace.
  It ignores the pawn, the VR body and the actors the hands hold. To check in the game: closed
  doors and cabinet doors block that channel.
- It stays separate from the controller state: that is data from the VR runtime, this is a
  question to the world.
- One trace from the head to the target. A head pushed through a wall in room-scale play is
  not checked.

Uses:

| Use | Target | When blocked |
|---|---|---|
| Grenade throw | the hand | no arming, no throw; disarm an armed grenade (item 3) |
| Firing through doors | the held weapon's muzzle | the weapon counts as obstructed |
| Picking up items from closed cabinets | the item | grab and distance grab are refused |
| Native weapon obstruction | the muzzle | the plugin drives the game's obstruction flag |

**The game's obstruction check.** Each tick `COMP_HackerInventory.TickCurrentEquippedWeapon`
calls `TraceWeaponObstruction`: a sphere trace (radius `WeaponObstructionRadius`, Camera channel)
from `PlayerCamera` along its forward vector, as long as the weapon's obstruction distance
(`LastObstructionDistance`, from the weapon's `ObstructionDistance`), ignoring the pawn. A hit
sets `IsScannerObstructed`; `UpdateWeaponObstruction` turns it into `IsWeaponObstructed` and
passes it to the arms' anim Blueprint and the weapon. `HandlePrimaryAttack` does not fire or
arm while it is set. In VR the mod attaches `PlayerCamera` to the right hand or the weapon
barrel, so the trace starts at the barrel: a barrel already through a door finds nothing and
the gun fires.

To replace it, the plugin writes `IsScannerObstructed` from the reach check and calls
`UpdateWeaponObstruction`. The game's own trace must then stop setting the flag. It is called
from Blueprint code, which UEVR's UFunction hooks do not see. Ways, in the order to try:

1. **Try first:** set `WeaponObstructionRadius` and the weapons' `ObstructionDistance` so that
   the native trace never hits.
2. Patch the bytecode of `TraceWeaponObstruction` so that it sets nothing, as the plugin
   already does for `ShouldFocusOnInteract`.
3. Write the flag after the game's tick every frame. This works only if input reads the flag
   before the next trace, which is not sure.
