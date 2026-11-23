# PR draft: Hold untracked VR poses

> **Status: draft, on hold. Nothing in this document is implemented yet.** Running the WMR room
> setup again did not stop the jumps (see "What was tried"). When the work is merged, the parts
> that still hold move into
> `documentation/grenades.md` ("Controller tracking state") and this file is deleted.

- **Branch:** `fix/hold-untracked-poses`
- **Title:** `fix(vr): hold the last tracked pose when the runtime loses position tracking`

## Summary

When the headset or a controller loses position tracking, the OpenXR runtime can report a
position metres away from the real one. The VR body moves the pawn with the head, so the player
is moved several metres sideways in one frame, often outside the room, and falls out of the map.

The plugin already hooks the runtime's `xrLocateSpace` (`openxr_runtime.cpp`). This PR makes
that hook hold the last tracked position of a space while its position is not tracked and the
reported position has moved too far from it. UEVR, the VR body and the game then never see the
far-away pose.

## The problem

Seen on 2026-11-18 with the HP Reverb G2 on Windows Mixed Reality: putting the controllers down
on a table, with the headset still on, moved the player 3 to 5 m sideways, and the player fell
out of the map.

### What the runtime reported

A temporary diagnostic in the hook logged the runtime's own poses (`[openxr_runtime][log_jump]`,
`[openxr_runtime][log_poses]`). Space `5E` is the headset, located against UEVR's space `5D`:

```
Space 5E (base 5D, flags 0x7) jumped 5.38 m: (-0.054, 0.012, 0.056) -> (3.394, 4.099, 0.665)
Space 7D (base 5D, flags 0x7) jumped 15.21 m: (-0.081, 0.011, -0.188) -> (-8.682, -12.011, -3.750)
```

- Flags `0x7` mean: orientation valid and tracked, position valid but **not tracked**
  (`XR_SPACE_LOCATION_POSITION_TRACKED_BIT`, `0x8`, is clear). The runtime still marks the
  position as valid, so UEVR uses it.
- The untracked headset position was always near the same far place: 3.4 to 5.1 m to one side
  and 4.1 to 5.6 m up. Untracked controllers jumped by up to 20 m.
- While tracked, the headset on the player's head reads about 0.0 m above the origin of UEVR's
  base space, also after the room setup was run again. So that space is most likely a local
  space at head height, not WMR's floor-level stage space. Which type UEVR creates is not
  checked yet.

### What the game did with it

A per-frame recording of the pawn and of UEVR's poses (`uevr.vr.get_pose`) showed:

| Frames | Headset (UEVR, m) | Pawn |
|---|---|---|
| 37930–37933 | (0.49, 0.36, 0.12) → (3.47, 4.65, 0.19) for 3 frames, then back | Moved 2.8 m and back. |
| 40415 | (−0.05, 0.01, 0.06) → (3.39, 4.10, 0.67) and stayed | Moved 3.3 m sideways, then fell (terminal speed 4000 cm/s). |

The pawn follows the headset's horizontal movement one to one: a horizontal headset move of
3.5 m moved the pawn 3.3 m. UEVR's room-scale movement is off (`VR_RoomscaleMovement=false`), and
the plugin never moves the pawn, so the VR body Blueprints move it with the head.

## What was tried

- **WMR room setup, run again, and a reset of UEVR's origin:** the player still jumped. The
  headset lost position tracking (flags `0x7`) and jumped 6.51 m, all controller spaces moved to
  the same far place, and the pawn moved 5.4 m and fell.
- **WMR runtime or Windows update:** none lately. `MixedRealityRuntime.dll` is from 2024.

## Design

### Rule

For each space the hook locates against UEVR's space:

- **Position tracked** (`flags & 0x8`): the pose passes through unchanged. The hook stores it as
  the space's last tracked position.
- **Position not tracked:** the runtime's position passes through while it stays within
  `kMaxUntrackedDrift` (proposed 0.5 m) of the last tracked position. When it moves further, the
  hook writes the last tracked position into the result instead.
- **Orientation:** always passes through. The headset keeps rotating while its position is lost.
- **No tracked position yet** (start of the session): the pose passes through unchanged.

A short loss near the body, such as a hand briefly out of the headset cameras, still uses the
runtime's estimate, which is close to the real hand. The far jumps never reach UEVR.

### Why in the hook

- The hook sees every pose before UEVR does, for every runtime (WMR, Oculus, SteamVR, Virtual
  Desktop), and already records each located space and its flags.
- UEVR, the VR body Blueprint (pawn movement, hands, camera), the plugin's controller velocity
  and the throws all get the same held pose. Nothing else has to change.
- A guard in the Blueprint would only protect the pawn movement; the hands and the camera would
  still jump.

### What else changes

- **The throw:** `VRControllers` already marks an untracked hand. A throw from it is disarmed
  instead (`grenades.md`, "VR throw: agreed behaviour"). This stays as it is.
- **The log:** one `[openxr_runtime][hold]` warning when a space starts and stops being held,
  with the distance. Not one per frame.
- **The temporary diagnostic** (`log_jump`, `log_poses`, `kJumpMeters`, `kPosesEveryCalls` in
  `openxr_runtime.cpp`) is removed in this PR.

### Code

- `openxr_runtime.cpp`: `detour` calls a new `hold_untracked(space, base_space, location)` after
  the runtime's call and before `record`. It keeps, per space, the last tracked position and
  whether the space is held now. It runs under the existing SRW lock.
- `openxr_runtime.hpp`: `LocatedSpace` gets `last_tracked_position` and `held`. The class
  comment says what the hook changes.
- `documentation/grenades.md`, "Controller tracking state": describes the hold.

Every function stays under 50 lines, as `architecture.md` says.

## Open questions

1. **Only spaces located against UEVR's space?** UEVR also locates spaces against others, for
   example to find its own grip and aim spaces. Holding only spaces with UEVR's stage space as
   base is the narrowest change.
2. **Hold the position or freeze it in place?** Holding the last tracked position in the
   tracking space keeps the head where it was relative to the room. When the player turns or
   walks with the stick, the held head moves with the pawn, as a tracked head would.
3. **A limit for long losses?** After some seconds without tracking (for example the headset
   lying on a table), should the hold stop, or stay until tracking comes back? Proposed: stay.

## Test plan

- **Simulator** (`tools\WmrSimHost`): the host can set a controller's tracking state
  (`tracking` command). Check that an untracked controller moved more than 0.5 m keeps its last
  tracked position in UEVR's pose and in `MotionControllerLeft` or `Right`, and that a move under
  0.5 m passes through.
- **Headset:** with the WMR setup that caused the problem, put the controllers down and take the
  headset off. The pawn must not move. The log shows `[openxr_runtime][hold]` lines instead.
- **Throw:** an untracked hand at the release still disarms instead of throwing.
