# How the game decides the active controller type

The game keeps one value that says which kind of controller the player is using. Menus, the
HUD and the button icons in texts read it to choose between keyboard key caps, mouse buttons
and gamepad icons. This page explains where the value lives, what changes it, who reads it,
and what the plugin does to it in VR.

## The value

`ActiveControllerType` is a variable of the player controller `CON_Hacker`
(`/Game/Blueprints/Characters/Hacker/CON_Hacker`). Its type is the Blueprint enum
`ENUM_ControllerType` with three values:

| Value | Meaning | Action name prefix |
|---|---|---|
| 0 | Keyboard and mouse | none, for example `Real_Interact` |
| 1 | Gamepad | `Gamepad_`, for example `Gamepad_Real_Interact` |
| 2 | JCMS: a Nintendo Switch Joy-Con used as a mouse | `JCMS_`, for example `JCMS_Real_Interact` |

The prefixes come from `FUNCLIB_GameSettings` (`GetGamepadInputActionPrefix`,
`GetJCMSInputActionPrefix`). Every input action exists once per controller type under these
names, and the key bound to an action is looked up by the prefixed name.

Two Boolean variables of `CON_Hacker` feed the value:

- `WasUsingGamepad`: true after the last key the player pressed was a gamepad key.
- `WasJoyConMouseEnabled`: true while the Joy-Con mouse sensor is preferred. Only set on the
  Switch build; on PC it is false from `InitializeJoyConMouseMode` on.

## What changes it

`UpdateControllerMode` on `CON_Hacker` computes the value from the two Booleans and
broadcasts `OnActiveControllerTypeChanged` when it changed:

```
if not WasUsingGamepad:        ActiveControllerType = 0   (keyboard and mouse)
else if not WasJoyConMouseEnabled: ActiveControllerType = 1   (gamepad)
else:                          ActiveControllerType = 2   (JCMS)
```

Three things lead to that function:

1. **Any key press.** `CON_Hacker` has an input event for the key `AnyKey`. Its handler computes
   `Key.IsGamepadKey() OR COMP_JCMS.ShouldPreferJoyConMouseSensor()` and passes the result to
   `SetIsUsingGamepad`. So a gamepad button or stick sets gamepad mode, and a keyboard key or a
   mouse button sets keyboard mode. Mouse movement alone is not a key and changes nothing.
2. **`SetIsUsingGamepad(State)`.** Stores `WasUsingGamepad` when it differs from the current
   value, broadcasts `OnUsingGamepadChanged`, then calls `UpdateControllerMode`. A call with the
   value that is already set does nothing.
3. **Joy-Con mouse state.** `COMP_JCMS` raises `OnJoyConMouseStateChange`; the handler stores
   `WasJoyConMouseEnabled`, sets the console variable
   `npad.JCMSControllerBackButtonsAreMiceButtons` and calls `UpdateControllerMode`.

At start, `InitializeIsUsingGamepad` sets `WasUsingGamepad` to true on consoles only. On PC it
starts false, so the game begins in keyboard and mouse mode until a gamepad key is pressed.

## Who reads it

Widgets read `ActiveControllerType` from the player controller and bind to
`OnActiveControllerTypeChanged` to refresh. These classes do, per the SDK:

- `WIDGET_ButtonLegend_Key` and `WIDGET_ButtonLegend_KeyComposite`: the button icons in texts
  and legends. They copy the value into their own `ControllerMode`, pick the action name with
  the matching prefix, look up its key and draw a key cap, a mouse button or a gamepad atlas
  cell. `tutorial-popups.md` describes that chain.
- `WIDGET_PlayerHUD`, `WIDGET_SimpleHUD`, `WIDGET_PseudospaceHUD`, `WIDGET_GameOverScreen`,
  `WIDGET_DifficultyConfigScreen`, `WIDGET_SplashScreen_Title` and `COMP_Scanner`.

`OnUsingGamepadChanged` is a second, older signal with only the gamepad yes or no; some of the
same classes bind to it.

## What the plugin does in VR

UEVR feeds the VR controllers to the game as an XInput gamepad, so the game switches to gamepad
mode at the first button press and back to keyboard and mouse mode when the real mouse is used.
The plugin keeps the game in gamepad mode: `handle_citadel_station_xinput` during play and
`handle_mfd_interactions` while the MFD is open call `SetIsUsingGamepad(true)` every input tick,
so legends and tutorial texts show controller icons. `VRMFD::restore_play_ui` also switches to
gamepad mode on every return to play, for example when the MFD or the pause menu closes. The
game draws the MFD cursor at the virtual mouse in both modes. Gamepad
mode in the MFD matters because in keyboard and mouse mode the camera panel copies the Windows
cursor into the virtual mouse whenever Slate sends a mouse move, and the game centres that
cursor when the MFD opens.

The plugin sends no Windows input for the MFD. `VRMFDPointer` (`vr_mfd_pointer.cpp`) drives
the game's own virtual mouse on `WIDGET_PlayerHUD.PANEL_Camera`, a `UCameraPanelWidget`. The
MFD widgets are perspective mesh widgets that this panel hit-tests, and the game uses the same
virtual mouse for gamepads:

- Pointing: the right hand's `WidgetInteractionRight` hits `MFDMaskComponent`, a widget
  component as large as the viewport at the place of the UEVR UI layer. `Get2DHitLocation` is
  a viewport pixel. `USlateBlueprintLibrary::ScreenToWidgetAbsolute` with
  `bIncludeWindowPosition = false` turns it into the desktop coordinates that
  `SetVirtualMouseScreenLocation` takes. The engine uses the viewport's own geometry, so the
  window mode, the monitor and the DPI scale need no code in the plugin. The pointer moves in
  `on_pre_engine_tick`, because the game stops polling XInput while it thinks the gamepad is
  disconnected, and then the XInput callback does not run. The callback sets it once more right
  before it presses a button, so a press always lands where the hand points, also if the game
  was in keyboard and mouse mode for a moment (a real mouse or keyboard was used).
- Hover in gamepad mode: some widgets take the hover only while the gamepad has moved the cursor
  in the last second. `WIDGET_MediaListElement` and `WIDGET_MediaCategoryListElement` check
  `PAWN_Hacker_Simple::HasGamepadMovedCursorRecently`, which reads `GamepadCursorMoveTimestamp`;
  the game sets it in `UpdateGamepadCursor` when the stick moves the cursor. The plugin sets it
  too whenever the hand moves the pointer, before it moves the pointer, because the panel sends
  the enter events from inside `SetVirtualMouseScreenLocation`.
- Buttons: the trigger is `VirtualMouseButtonDown/Up(LeftMouseButton)`, the grip the right
  button. The grip that closes the MFD at the left wrist is not also a right click.
  `close_mfd` calls `ResetMouseStates`, so a button held while the MFD closes is released.
- Wheel: the right stick up and down. On the map tab it calls `HandleZoom`, the game's own
  wheel input, which zooms only while the pointer is over the map. On the media tab it
  scrolls the media list, or the open log, directly; the game gets the wheel for these
  scroll boxes from Slate, which the virtual mouse does not send. The open tab is read from
  `CurrentMFDTab`, because the tab panels report `IsVisible()` true on every tab.
- When the MFD opens, the game puts the virtual mouse on the first inventory item (its gamepad
  behaviour). The plugin moves it to the hand on the next tick.
- Software cursor: the title screen registers its crosshair as the mouse cursor widget for
  `EMouseCursor` None and Default, and the game does not set it back. In the MFD, where the game
  shows the mouse cursor, Slate would draw it as a second cursor at the Windows cursor, which
  the game centres and the plugin does not move. `VRMFD::hide_software_cursor` registers a new
  `WIDGET_EmptyCursor` (the game's configured default cursor) for both whenever the MFD opens.
- Tab legends: in gamepad mode the tab bar shows LB and RB as "previous tab" and "next tab"
  (`WIDGET_MFDControllerBumpers`). The plugin does not switch tabs with them and uses RB (the
  grip) as the right click, so `VRMFD::hide_tab_bumper_legends` hides them (Hidden, so the tabs
  keep their places) whenever the MFD opens.
- Auto-equip: the game equips an item when it lands in a bag slot while no weapon is
  equipped (`InventoryBag.CreateItemInSlot` checks `ITEM_Base.ShouldAutoEquip`, the item's
  `AutoEquip` or `ForceEquip` flag, then calls `SetEquipSlotActive`). Dropping a weapon in the
  MFD puts it into a slot again, so an empty-handed player got it drawn into the hand.
  `VRMFDInventory` (`vr_mfd_inventory.cpp`) turns the held item's `AutoEquip` flag off while it
  is on the MFD cursor and puts it back on the tick after the drop and when the MFD closes. A
  weapon picked up in the world still equips. `tests\features\weapon-auto-equip` checks this.

Gamepad mode has one effect on play that does not work in VR: `ShouldFocusOnInteract` on
`INTERACT_Focusable_Base`, overridden by `INTERACT_Keypad` and `PUZZLE_Base`, returns
`IsUsingGamepad() OR the "focus on puzzles" setting`, and a true result locks the camera onto
a keypad, a vending machine or a puzzle. `SystemShockVR\focus_interaction_patch.cpp` makes the
three functions always return false by patching their bytecode in memory: the first
instruction becomes a jump to a `Result = false` that a return follows. The keypad and puzzle
scripts end with such an epilogue; the base class has it as its "already channeling" branch. The
functions are only called from other Blueprint functions, which a UFunction hook does not see,
so the patch is the only way in. It is checked again every 600 ticks in case a class was
loaded anew. The check finds the functions with `ObjectLookup::find` (see
`documentation\bridge-sdk-warmup.md`), not `find_uobject`: `PUZZLE_Base` is not loaded in
cyberspace, and a `find_uobject` miss there cost about 105 ms, a stutter every 600 ticks.
In cyberspace the check does not run at all; there are no focusable interactables there. The "focus on puzzles" option therefore has no effect in VR either.
