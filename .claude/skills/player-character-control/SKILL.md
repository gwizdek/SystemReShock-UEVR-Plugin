---
name: player-character-control
description: Control the player character in the running game without the headset - walk paths, turn, look, move the hands, press buttons and keypads, aim, shoot and interact - through a simulated Windows Mixed Reality headset (tools/WmrSimHost), and measure the result through the UEVR MCP API. Use when a test needs the player to move somewhere, look somewhere, reach for or press something, or when the user asks Claude to drive the character.
---

# Player character control

Claude drives the player through the same input path as the real headset:

1. `tools\WmrSimHost` installs one simulated WMR headset with two 6-DOF controllers and takes
   commands over a named pipe: head rotation, body turn and move, controller pose, sticks,
   buttons, tracking state.
2. The Windows Mixed Reality runtime reports that headset to UEVR over OpenXR, exactly as it
   reports the G2. The plugin and the game see normal VR input.
3. The UEVR MCP plugin (`uevr_mcp.dll`, HTTP on `127.0.0.1:8899`) reads the result: pawn
   position, rotations, VR body components, the log. See `.claude/skills/uevr-mcp/SKILL.md`.
4. `scripts\game\` opens the main menu, loads saves and opens or closes the pause menu.

`scripts\pc.py` in this skill folder wraps all of it. Run it with `python` from the repository root.

## Set up a session

Steps 2 and 4 are clicks in the Mixed Reality Portal. Ask the user to do them.

1. **Build the host** once, or after a change in `tools\WmrSimHost`:
   `dotnet build tools\WmrSimHost\WmrSimHost.csproj -c Release`. It needs the Microsoft
   Perception Simulation package in `C:\Program Files\Microsoft Perception Simulation`.
2. **Game closed, Portal open, Portal simulation off.** In the Portal, "For developers" →
   Simulation must be **Off**, so that the Portal has no simulated headset of its own.
3. **Start the host** in the background (Bash `run_in_background`), then wait for the line
   `ready on \\.\pipe\WmrSimHost`:
   ```
   tools/WmrSimHost/bin/Release/net48/WmrSimHost.exe run 0
   ```
   0 runs until `shutdown`. A number is a time limit in seconds; when it runs out, the headset is
   removed and the game has to be restarted, so use 0 for a session. Exactly one
   "Perception Simulation Headset for Windows Mixed Reality" must now be listed:
   `powershell -NoProfile -Command "Get-PnpDevice -PresentOnly | Where-Object FriendlyName -like 'Perception Simulation*'"`.
4. **Portal check.** The Portal must show the simulated headset, not the G2. In its simulation
   panel, "Use keyboard for simulation", "Use mouse for simulation" and "Use gamepad for
   simulation" must be **unticked**: while ticked, the Portal's input replaces the host's poses
   and sticks. Buttons still get through, so a press test alone does not show the problem.
5. **Start the game** the normal way (the `/run-and-inject` skill or
   `scripts\run-and-inject.ps1`). The UEVR log must show
   `[vr_controllers][ensure_hook] hooked xrLocateSpace of MixedRealityRuntime.dll`. The hands'
   tracking changes are logged only with `log_controller_tracking = 1` in `[debug]` of the mod's
   settings file (a test sets it with `plugin_settings.ini_values`); the plugin window always
   shows both hands' state.
6. **Get into the game:** `scripts\game\main-menu.ps1`, then
   `scripts\game\load-save.ps1 -Name QuickSave -Wait` (or another save; `-List` shows them).
7. **Turn god mode on:** `pc.py god on`, so that enemies, falls and hazards cannot kill the player
   during a test. Loading a save turns it off, so run it again after every load. Use god mode
   only in sessions with the simulator, not when the user plays.

## Commands

```
python .claude/skills/player-character-control/scripts/pc.py <command>
```

| Command | What it does |
|---|---|
| `pose` | Pawn position, yaw and class. |
| `near DOOR [--radius 3000]` | Actors whose name contains the text, nearest first, with distance, direction (yaw) and height difference. |
| `map [--radius 800] [--step 50]` | Floor height map from downward line traces. `=` the player's floor, `.` z ≈ 0, digits = height / 20 cm (ramps, steps), `#` higher than the player's floor, `P` the player. Rows run from +y down to -y, columns from -x to +x. |
| `face 180` | Turns the body until the pawn's yaw is 180. |
| `turn -45` | Turns the body by -45 degrees. |
| `walk x1,y1 x2,y2 ...` | Walks through waypoints (cm): aims at the next point, pushes the left stick for 0.5 s, re-reads the position, repeats until within 40 cm. |
| `goto x y [z]` | Walks to any point along a path that the game's own navigation plans (see "Paths and movement without the stick"). `z` defaults to the player's floor. Stops at the reachable point nearest the target. Prints `no path to ...` and exits with 1 when nothing reaches it, for example behind a closed door. Does not turn the view. |
| `look 30 [--pitch -10]` | Sets the head yaw and pitch relative to the body. `look 0` resets it. |
| `aim <actor>` or `aim x y z` | Faces the target and turns the right controller until the weapon points at it. Prints the remaining error and what the weapon's ray hits. |
| `shoot <actor> [--max-shots 10]` | Shoots until the actor's `IsAlive` is false. Backs away while aiming and fires only when the weapon is not obstructed and the aim error is under 4 degrees. See "Weapons". |
| `select`, `select 1`, `select sparq` | Without an argument, lists the hotbar slots and their items. With a slot number or part of an item name, selects that slot through the plugin's VR item selector, then prints the equipped weapon. Selecting a consumable uses it. |
| `give <item> [count]` | Adds items to the inventory, for example `give FragGrenade 3` or `give medipatch 2`. The item is any loaded class under `/Game/Blueprints/Inventory/Items/` whose name contains the text; when more than one matches, it lists them. Prints the count before and after. |
| `interact` | What the B button does: calls the pawn's `GamepadInteract`, which acts on what the weapon points at. Aim first. |
| `god on`, `god off`, `god status` | God mode. Calls the game's own cheat `SetGodMode` on the player controller, which locks the pawn's health, and reads the lock back. The game's console command for it (`ke * SetGodMode 1`) does nothing, because the Shipping build leaves out `ke`. |
| `press <actor> [--component BoxCollision] [--hand right] [--field Name] [--gap 10]` | Presses the component with the index fingertip: calibrates the hand, brings the fingertip `--gap` cm in front of the component, then pushes 0.5 cm every 0.2 s along the player's facing. A press counts when the UEVR log gets `Tried Interacting with:  <actor name>`, or, with `--field`, when that bool field of the actor changes. |
| `shot file.jpg` | Desktop screenshot of the game. |

`walk`, `goto`, `face`, `aim`, `shoot` and `press` close the pause menu first.

A typical task: `near` to find the target, `goto` its position, `face` the target, then `press`,
`aim` and `interact`, `shoot`, or `shot`. Use `walk` when a test is about stick movement itself.

## Weapons, buttons and interact

- **The weapon aims the camera.** The game attaches `PlayerCamera` to the weapon (socket
  `Laser`), so shots and the interact trace follow the right hand. `scripts\combat.py` turns the
  simulated right controller and reads the camera direction back. One degree of controller yaw
  turns the aim one degree to the left; one degree of pitch raises it about one degree.
- **A shot counts only when `CurrentMagazineAmmo` drops** on the equipped weapon
  (`COMP_HackerInventory.CurrentEquippedWeapon`). The trigger reaches the game even when the
  weapon cannot fire.
- **The weapon does not fire when something is too close in front of it:** a wall, or an enemy in
  melee range (about 1.2 m). The inventory's `IsWeaponObstructed` shows it. Stand about 1 m away
  from walls. Enemies like the mutants close in fast, so `shoot` backs away while it aims: the
  path follower keeps the facing, so the weapon stays on the enemy.
- **Check line of sight from the weapon** (`combat.can_see`), not from head height. A half-height
  lattice wall blocked the weapon but not a ray 150 cm above the floor.
- **Plan paths to a point next to an enemy,** not to its location. Its own cells count as taken,
  and the plan fails.
- **The simulator has no A, B, X or Y button.** Perception Simulation emulates the first WMR
  motion controller (trackpad, menu, stick, trigger, squeeze). The G2 controller's buttons use
  another OpenXR profile. UEVR's bindings for the simulated controller give no gamepad button
  for a trackpad click, and `uevr_input_gamepad` buttons do not reach the game either.
  `interact` calls `GamepadInteract` instead, which is what the B action calls.
- **Finger presses need the player close:** the arm reaches about 65 cm from the pawn. Stand
  25-30 cm from a panel, for example by walking toward a point just past it. A keypad's digits
  are the components `TargetBox0` to `TargetBox9` (`pc.py press <keypad> --component TargetBox4
  --hand left`; the right hand holds the weapon). `TargetKeycodeValue` holds the code.
- **The VR item selector** opens while the right stick click is held (`_BP_VRBody_C.ItemSelectorRight`,
  slots in `HotbarSlots`). The slot that the right hand's `WidgetInteractionRight` pointer hovers
  is activated on release. `scripts\selector.py` holds the click, turns the right controller
  until `GetHoveredWidgetComponent` returns the slot, releases, and restores the controller. The
  pointer turns less than the controller (about 0.75 degrees per degree), so it measures this
  each time. A slot widget's `SlottableObject` is its item. Do not start it with the right hand
  at the left wrist: the same click does something else there.
- **Items:** the game's developer cheats sit on the player controller `CON_Hacker_C`
  (`GrantItem`, `GrantLoadout`, `RefillVitals`, `SetGodMode`, ...). Its hidden debug menu runs
  them as `ke` console commands, which the Shipping build leaves out. `CON_Hacker_C.GrantItem`
  also finds nothing in Shipping, because its class lookup (`GetBlueprintClasses`) returns no
  classes. `scripts\items.py` calls what it ends with, `COMP_Inventory_C.GrantItem` on the
  pawn's `COMP_HackerInventory`, with the class and a count.
- Doors: `DoorState` 0 closed, 3 opening, 2 open, 1 closing. A door closes about 5 s after it
  opens; `goto` through it right after it is open.

## Paths and movement without the stick

The game has no Unreal nav mesh, so the engine's `SimpleMoveToLocation` and
`FindPathToLocationSynchronously` find nothing. NPCs plan their routes with the game's native
voxel navigation (`VoxelNavAgentComponent`, 50 cm cells). Their movement component then calls
`AddMovementInput` on the pawn every tick. They use no input device.

The player pawn has the same nav agent, in its field `COMP_VoxelCullableNavAgent`.
`scripts\pathing.py` uses it the same way:

1. `plan` calls `TryPathToLocation` on the player's agent, reads the points with
   `GetVoxelPathLength` and `GetWorldPathPointAtNodeIndex`, then calls `TryStopPathing`. A point's
   z is 25 cm above the floor. A long route can come back in parts, so `goto` plans again from
   where each part ends.
2. `follow` starts a frame callback (`mcp.on_frame`) in the UEVR MCP Lua state. Every frame it
   reads the pawn's position and writes the direction to the next point into the pawn's
   `ControlInputVector`, which is what `AddMovementInput` does. It moves to the next point within
   30 cm and clears the input at the end.

The pawn walks at walking speed and keeps its facing; the view does not turn toward the path.

Raw host commands (`status`, `stick`, `button`, `analog`, `tracking`, `pose`, `head`, `turn`,
`move`, `release`, `device`, `shutdown`) are in `tools\WmrSimHost\README.md`. Send one with
`tools/WmrSimHost/bin/Release/net48/WmrSimHost.exe send '{"cmd":"status"}'`.

## Measured facts

- UEVR runs in HMD aim mode: the body follows the head. A head yaw or body turn of +N degrees
  raises the pawn's yaw and the control rotation by exactly N.
- Left stick at full deflection for 2 s moves the player about 5.5 m along its facing.
- `goto` from the lower Medical room up the ramp to the cryobed (about 8.5 m, 18 path points)
  took under 2 s.
- Right stick at full deflection for 1 s turns the view about 133 degrees through the plugin's
  smooth turn (`handle_smooth_turning`, look sensitivity 5).
- The pawn's z is its capsule center, about 82 cm above the floor.
- A simulated hand position moves the fingertip about 95 cm per simulated meter. The axis
  mapping depends on the facing; `press` measures it each time. Facing west (yaw 180), hand
  +x, +y, +z moved the fingertip to world -y, +z, +x.
- The finger press on `INTERACT_Button_Closet` registered when the fingertip center was about
  3 cm in front of the button's `BoxCollision` face (the finger collision's radius).
- Simulated buttons (Menu, grip, trigger) reach the game through UEVR. The Menu button opens
  the pause menu.

## Where to read the result

- Pawn: `K2_GetActorLocation` and `K2_GetActorRotation` on the pawn from `/api/player`.
- View direction: `GetControlRotation` on the player controller.
- Hands: the VR body actor `_BP_VRBody_C` in `/Game/Maps`, components `MotionControllerLeft`,
  `MotionControllerRight`, `LeftIndexFingerCollision`, `RightIndexFingerCollision`
  (`K2_GetComponentLocation`).
- Interactions: `[Blueprint] [info] Tried Interacting with:` in the UEVR log.
- Screenshots (`pc.py shot`, `uevr_screenshot`) show the desktop view, which does not follow the
  headset's own rotation. The Portal's preview window cannot be captured.

## Rules and pitfalls

- **One host, and only the host installs the headset.** The simulated headset belongs to the
  process that installed it: it disappears when that process exits, and an install from another
  process replaces it. Never call `InstallSimulatedHeadset` anywhere else. A second host refuses
  to start.
- **Stopping the host removes the headset.** The game then loses its VR headset. Close the game
  first, then send `{"cmd":"shutdown"}`.
- **Many switches between the simulator and the real headset can slow the real headset down.**
  After a day of switching, the game on the G2 ran at 65-72 fps: `stat unit` showed GPU 15 ms
  while the GPU was only about 50 % busy and nothing else used CPU or GPU, so frames waited on the
  Mixed Reality runtime. A restart fixed it. The Perception Simulation services keep running after
  `shutdown`, and the Portal process stays the same through every switch.
- **Do not use the Portal's Simulation toggle or the Perception Simulation Control app while the
  host runs.** Switching the Control app's headset on once removed the simulated headset and the
  Portal fell back to the G2.
- **The game pauses when its window loses focus,** for example when the user clicks another
  window. While paused the hands and body do not move, and the plugin's menu auto-recenter
  undoes a turned head after 2.5 s. The `pc.py` helpers close the menu; raw host commands do not.
- **UEVR counts the controllers as in use only after a VR button or stick input** in the last
  5 minutes. Before that it reports no gamepad to the game.
- **The UEVR MCP gamepad override (`uevr_input_gamepad`) cannot turn the view:** it is applied
  after the plugin, which reads the right stick for the smooth turn. Use the host's sticks.
- **`/api/vr/poses` of the UEVR MCP showed an identity head and fixed controllers** while the
  game saw the simulated poses. Measure in the game instead.
- Git Bash removes a backslash from `\\?\` device paths. Build such paths inside a program.

## End the session

1. Close the game.
2. `tools/WmrSimHost/bin/Release/net48/WmrSimHost.exe send '{"cmd":"shutdown"}'`.
   The simulated headset is removed and the Portal shows the G2 again.
