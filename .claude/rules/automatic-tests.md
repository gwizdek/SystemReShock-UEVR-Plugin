# Automatic Tests

> These rules apply to everything under `tests\`: writing, changing and running automatic tests.

Automatic tests drive the running game in VR without a person. Input comes from the simulated
Windows Mixed Reality headset (`tools\WmrSimHost`), the same way the real controllers reach the
game. Results are read from the game through the UEVR MCP plugin's HTTP API.

## Layout

| Folder | What goes there |
|---|---|
| `tests\features\<feature>\` | One folder per feature, for example `mfd-virtual-mouse`. It holds the test scripts of that feature, named `test_<what>.py`. |
| `tests\test-scripts\` | Small reusable modules that any feature test can use. Each module does one kind of thing. |

The modules in `tests\test-scripts\`:

| Module | What it does |
|---|---|
| `game_api.py` | Calls into the game (UFunctions, fields, class default objects). Reuses the `player-character-control` skill's `uevr.py` and `simhost.py`; do not copy them. |
| `game_session.py` | Title screen, video settings, loading a save (god mode goes on after every load). |
| `game_window.py` | Reads and moves the game window, reads the Windows cursor. |
| `uevr_settings.py` | Sets UEVR mod values for the length of a test and restores the profile's values. |
| `vr_input.py` | Controller input: hand rotation, trigger, grip, thumbstick. |
| `waits.py` | Waits that poll for a state. |
| `hand_pointer.py` | Points the right hand at a screen pixel with the fewest poses. |
| `hand_moves.py` | Moves a hand's motion controller to a world point in one pose after a 3-pose calibration per level; swings a hand for a physical throw. |
| `plugin_flags.py` | Sets a plugin switch that has no ini key (for example the physical grenade throw) in the running plugin for the length of a test. |
| `plugin_settings.py` | Sets keys of the mod's settings file (`system_reshock_vr_config.ini`) for the length of a test, makes the plugin read it, and puts the file back byte for byte (see "Mod settings" below). |
| `mfd.py`, `mfd_actions.py` | MFD state, element positions, and clicks made of real input. |
| `inventory.py` | The inventory grid in the MFD: items, free cells, where to point to pick up or drop an item, the equipped weapon. |
| `test_saves.py` | Creates and deletes the per-feature test saves (see "Test saves" below). |
| `report.py` | Collects checks, prints them, gives the exit code. |

Put a function in `tests\test-scripts\` as soon as a second feature could use it. Keep a
feature's own steps in its test file. Keep modules short and functions under 50 lines, as
`architecture.md` says.

## Writing a test

1. **Start from a known state.** Go to the title screen, set what the test needs (for example
   video settings), then load a save; `game_session.start_level` does all three. Do not depend
   on what an earlier test left behind.
2. **Act with real input.** Move the hands and press the buttons through the simulator. Call game
   functions only for setup and teardown (loading, opening a menu before the step under test,
   putting a picked-up item back), never for the action the test is about.
3. **Check through the game's state.** Read fields and call getter functions. Every check has a
   name and a detail that shows the measured values.
4. **Keep going after a failure.** A failed step is a failed check; the next step still runs.
5. **Restore what you changed.** Video settings, UEVR mod values, the window position. Use
   `finally` or a context manager so it also happens after an error.
6. **Describe the test in its docstring:** what it checks, what it needs, how to run it.
7. **Exit with code 1 when a check failed**, so a script or a person can tell at once.

## Test saves

Each feature loads its own save, named **`test-save_{feature}`**, for example
`test-save_weapon-auto-equip`. Use lowercase letters, digits and `-` in the feature name.

- `test_saves.ensure(feature, source_save, prepare)` creates it the first time: it loads
  `source_save`, runs `prepare()` to set up the state the feature needs (for example holster the
  weapon), and lets the game save it. Later runs load it as it is.
- **The game must write a test save itself** (`GI_SinglePlayer.SaveGameInternal`). A `.sav` file
  copied into the Steam save folder is not seen while Steam runs, Steam Cloud puts its own version
  back when the game starts, and replacing a file the game wrote crashed the game once.
- When `source_save` or `prepare` change, delete the save with `test_saves.delete(feature)`, which
  goes through the game and also removes the file.
- Test saves never overwrite a player's save, but they appear in the player's Load menu.
- Check the starting state the test needs after the load, and wait for it to settle: right after
  a load the game reports no equipped weapon and equips the saved one a moment later.

## Mod settings

A test changes the mod's own settings, for example the physical grenade throw, only with
`plugin_settings.ini_values`:

```python
with ini_values({("explosives", "physical_grenade_throw"): "0"}, report):
    ...
```

- It writes the keys into `system_reshock_vr_config.ini` and sends the UEVR custom event
  `system_reshock_vr.reload_settings` through the UEVR MCP plugin
  (`POST /api/plugins/custom_event`). The plugin reads the file again only on that event; it
  does not watch the file.
- It saves the file's bytes first and writes them back at the end, also after an error. A copy
  of the original stays next to the file as `system_reshock_vr_config.ini.test-backup` while the
  block runs. The next `ini_values` block puts back a copy that a killed run left;
  `python tests\test-scripts\plugin_settings.py restore` does it without a test.
- The restore is a check in the report: the file must equal the saved bytes.
- Blocks do not nest. Put every key the test needs into one block.
- Do not press Apply on the VR options page inside a block. The plugin then writes its copy of
  the settings, test values included.

## Display

Every test runs in the default display, `game_session.DEFAULT_DISPLAY`: **windowed 1920x1080**.
`game_session.start_level(save)` sets it on the title screen before it loads the save.

In simulator sessions the default display is the normal state of the game. Tests,
investigations and short scripts all use it; the player's own resolution does not matter there
and is not restored. Only a test that needs other display settings changes them, and it puts
the default display back at the end.

- **Windowed, not borderless.** Borderless ignores the resolution setting and always uses the
  desktop's resolution, so it would differ between machines.
- **1920x1080** is the smallest size the mod supports. `uevr.screenshot` captures the game at
  its viewport size, and at 1920x1080 even the smallest MFD text (quickslot labels, item counts)
  is clear in a screenshot.
- On a desktop that is itself 1920x1080 the window does not fit with its title bar, and Windows
  makes it smaller. Read the viewport size from the game instead of assuming it.
- A test whose feature depends on the display runs its own configurations instead, as
  `mfd-virtual-mouse` does with windowed and borderless sizes and window moves.

## Making a test fast

Optimizing is a step of writing every test, not something for later. Measure the time and the
number of poses, and print both at the end of each run.

- **Use as few poses as possible.** Never sweep or search with the hand when the game can say
  where something is. Take positions from the game (for MFD widgets
  `GetProjectedWindowBounds`, `GetProjectedCellLocationFromGridCoordinates`), turn them into the
  pose that reaches them, and set that pose once. `hand_pointer.py` calibrates once per level
  with 3 poses and then reaches a target in one pose.
- **Send simulator commands through the pipe.** `simhost.send` writes to the host's named pipe
  directly, about 0.1 ms per command; starting `WmrSimHost.exe send` for each one costs about
  33 ms.
- **Model how input maps to the game, and calibrate it once.** Measure first (a small grid of
  poses), find the model that fits, and solve for the pose in closed form. A linear guess
  over long moves costs correction poses.
- **Aim only as precisely as the target needs.** A point within 30 % of the element's smaller
  side is on it.
- **Poll, do not sleep.** Wait for the state the step expects (`waits.wait_until`) with a
  timeout. Use a fixed sleep only where the game gives nothing to poll, and keep it short.
- **Turn off smoothing.** Set `UObjectHook_AttachLerpEnabled` to false for the test
  (`uevr_settings.mod_value`): a hand pose then reaches the game in one frame (about 100 ms
  through the simulator) instead of easing in over about 700 ms.
- **Order the steps to keep moves short**, and reuse samples: every pose that `hand_pointer.py`
  sets is also an accuracy sample.
- **Do the slow setup once per configuration.** Title screen plus load is about 10 s.
  Applying the display costs about 2 s more and is skipped when the game already has it.

## Running tests

The game must run with UEVR and the UEVR MCP plugin, and the simulator host must run:

```powershell
tools\WmrSimHost\bin\Release\net48\WmrSimHost.exe run 0
python tests\features\mfd-virtual-mouse\test_mfd_virtual_mouse.py
```

See the `player-character-control` skill for starting the host (the Mixed Reality Portal's own
simulation must be off; `run 0` has no time limit). Tests turn god mode on after every load;
use it only in simulator sessions, never while a person plays.

Things that disturb a run:

- The game opens its pause menu when it reports the gamepad as disconnected
  (`PAWN_Hacker_Simple.OnControllerConnectionStateChange`), for example about 5 minutes after
  the last controller input. `game_session.load_save` closes it after a load.
- While the MFD is open the game keeps the Windows cursor inside its window, so moving the window
  can move the cursor. A physical mouse moved during a run also shows up in cursor checks.

## Files

Python 3, standard library only. Open text files with `encoding="utf-8"`. New files use CRLF
like the rest of the repository (see `line-endings.md`).
