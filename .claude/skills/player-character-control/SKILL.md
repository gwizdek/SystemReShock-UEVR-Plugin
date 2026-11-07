---
name: player-character-control
description: Control the player character in the running game without the headset - walk, turn, look, move the hands and press buttons - through a simulated Windows Mixed Reality headset (tools/WmrSimHost), and measure the result through the UEVR MCP API. Use when a test needs the player to move somewhere, look somewhere, reach for or press something, or when the user asks Claude to drive the character.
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
   tools/WmrSimHost/bin/Release/net48/WmrSimHost.exe run 7200
   ```
   The number is a time limit in seconds; 0 runs until `shutdown`. Exactly one
   "Perception Simulation Headset for Windows Mixed Reality" must now be listed:
   `powershell -NoProfile -Command "Get-PnpDevice -PresentOnly | Where-Object FriendlyName -like 'Perception Simulation*'"`.
4. **Portal check.** The Portal must show the simulated headset, not the G2. In its simulation
   panel, "Use keyboard for simulation", "Use mouse for simulation" and "Use gamepad for
   simulation" must be **unticked**: while ticked, the Portal's input replaces the host's poses
   and sticks. Buttons still get through, so a press test alone does not show the problem.
5. **Start the game** the normal way (the `/run-and-inject` skill or
   `scripts\run-and-inject.ps1`). The UEVR log must show
   `[controller_tracking][ensure_hook] hooked xrLocateSpace of MixedRealityRuntime.dll` and both
   hands `tracked`.
6. **Get into the game:** `scripts\game\main-menu.ps1`, then
   `scripts\game\load-save.ps1 -Name QuickSave -Wait` (or another save; `-List` shows them).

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
| `look 30 [--pitch -10]` | Sets the head yaw and pitch relative to the body. `look 0` resets it. |
| `press <actor> [--component BoxCollision] [--hand right] [--field Name] [--gap 10]` | Presses the component with the index fingertip: calibrates the hand, brings the fingertip `--gap` cm in front of the component, then pushes 0.5 cm every 0.2 s along the player's facing. A press counts when the UEVR log gets `Tried Interacting with:  <actor name>`, or, with `--field`, when that bool field of the actor changes. |
| `shot file.jpg` | Desktop screenshot of the game. |

`walk`, `face` and `press` close the pause menu first.

A typical task: `near` to find the target, `map` to find a way to it, `walk` along waypoints on
walkable cells, `face` the target, then `press` or `shot`.

Raw host commands (`status`, `stick`, `button`, `analog`, `tracking`, `pose`, `head`, `turn`,
`move`, `release`, `device`, `shutdown`) are in `tools\WmrSimHost\README.md`. Send one with
`tools/WmrSimHost/bin/Release/net48/WmrSimHost.exe send '{"cmd":"status"}'`.

## Measured facts

- UEVR runs in HMD aim mode: the body follows the head. A head yaw or body turn of +N degrees
  raises the pawn's yaw and the control rotation by exactly N.
- Left stick at full deflection for 2 s moves the player about 5.5 m along its facing.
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
