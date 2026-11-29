# PR draft: Headlamp on the left hand

> **Status: draft, nothing built.** This file describes how the game and the plugin handle the
> headlamp today and plans the change. When the work is merged, the parts that still hold move
> into a document under `documentation/` and this file is deleted.

- **Branch:** `feature/headlamp` (plugin repository and Unreal project)
- **Title:** `feat(vr): carry the headlamp on the left hand`

## Summary

In the flat game the headlamp sits on the player's head and lights where the player looks. In
VR the plugin moves the game's camera to the right hand, so the light follows the weapon. This PR
puts a small headlamp on the back of the left hand instead:

- The lamp shows while the vision unit hardware is in the inventory: the headlamp, or the
  infrared unit that replaces it.
- Switching the vision unit on lights the lamp, with either version. The infrared unit also
  keeps its own night vision.
- The light comes from the lamp and points where the left controller points.
- While the left hand is fully on a weapon's grip, the light points along the weapon, so the
  player can aim and light the target with both hands on it.

Most of the work is in the plugin. The VR body Blueprint gets the lamp component and shows or
hides it when the hardware changes, because only Blueprint receives that event.

## The game today

### The hardware

The headlamp is version 1 of the "Head-Mounted Vision Unit" hardware:

| Class | Parent | What it does when switched on |
|---|---|---|
| `HARDWARE_VisionUnit_Base` | `ITEM_HardwareBase` | `UpdateHardwareState(true)` calls `ActivateVisionUnit`, which calls `OnVisionUnitActivated(Character)` and starts the energy drain (`EnergyDrainModData`). Off: `DeactivateVisionUnit`, `OnVisionUnitDeactivated`, and the drain ends. The toggle input is `Real_HardwareLantern`. |
| `HARDWARE_HeadLamp` (v1) | `HARDWARE_VisionUnit_Base` | On: `PAWN_Hacker_Implant.HeadlampLight.SetIntensity(1500)`. Off: `SetIntensity(0)`. Except on the easiest difficulty, it also starts a 0.25 s timer (`EVENT_OnHeadLampVisualDetectionTick`): an enemy within 750 cm in front of `PlayerCamera` notices the light. |
| `HARDWARE_InfraredUnit` (v2) | `HARDWARE_VisionUnit_Base` | Upgrades the headlamp (`ItemClassToUpgrade` is `HARDWARE_HeadLamp`). On: `PAWN_Hacker_Simple.NightVisionStart()`, a post-process effect. **It gives no light.** |

In VR the HUD's vision unit button (`WIDGET_HardwareButton_VisionUnit.ToggleHardware`) switches
it. The plugin calls that button for the grip-release gesture near the shoulders
(`plugin.cpp`, "toggle VisionUnit gesture").

### When hardware is installed

There is no event only for installed hardware. Hardware goes into its own bag of the hacker's
inventory, and every bag change is broadcast twice: on the bag
(`InventoryBag.OnBagChanged(SlotIndex)`) and on the inventory
(`COMP_Inventory.OnBagChanged(Bag, SlotIndex)`).

- The HUD's hardware buttons bind the hardware bag (`WIDGET_HardwareButton.EVENT_OnHardwareBagChanged`)
  and set their `HardwareItem` from it.
- `_BP_VRBody.CustomEvent_BagChanged` is already bound to `COMP_HackerInventory.OnBagChanged`
  (for the quick consumables), so it also runs when hardware is added, upgraded or removed.
- `ITEM_Base.OnAddedToInventory` runs on the new item, but Blueprint calls it directly, so a
  UEVR function hook never sees it.
- A UEVR hook on `EVENT_OnHardwareBagChanged` would fire, because delegate broadcasts go through
  `ProcessEvent`. But any UEVR function hook pins the plugin: the hot loader can no longer swap
  it (see `documentation/plugin-hot-reload.md`).

So the VR body's `CustomEvent_BagChanged` is the place to react.

### The light

`HeadlampLight` is a `SpotLightComponent` of `PAWN_Hacker_Implant`, not a Niagara effect:

| Setting | Game default |
|---|---|
| Parent | `PlayerCamera`, no socket |
| Relative location | (0, -10, 4): 10 cm left of the camera, 4 cm up |
| Relative rotation | roll 90 |
| Cone | inner 30, outer 35 |
| Intensity | 0 (off); the hardware sets 1500 |
| Colour | (255, 250, 232) |
| Light function | `M_Headlamp_LightFunction` (cookie `T_HeadlampCookie`) |
| Shadows | off |

The only Niagara effect on the headlamp is the pickup's `FlashingLight`, a small blinking
light on `PICKUP_HeadLamp`. The hand lamp does not use it.

### Where the light is in VR now

The light moves with `PlayerCamera`, and the VR body moves `PlayerCamera`:

- `_BP_VRBody.ChangeEquippedWeapon` attaches it to `GetLaserAttachmentParams(...)`: the weapon
  mesh's laser or barrel socket for guns, `MotionControllerRight` for other item categories.
- With no weapon equipped, the VR body attaches it to `MotionControllerRight`.
- `VRBody::reset_player_camera` puts it back on `LookPivot` for the surgery machine and the
  respawn chamber, after the holster (`handle_deferred_camera_reset`).

So today the headlamp lights where the right hand's weapon points, from 10 cm beside it.

The weapon's direction includes its offset from the hand: the shotgun's anim BP
(`ANIMBP_Shotgun.GetDefaultParams`) pitches the gun 15 degrees at `RightHandGunSocket`.
`PlayerCamera` sits on the gun's own socket, so its forward vector follows the barrel, pitch
included. The right controller's forward vector does not.

### What the plugin does now

`plugin.cpp` already tunes the light. This PR keeps the shadows, the longer reach, the energy
drain and the dimming, and changes the beam (see "The beam"):

- `prepare_pointers` sets `m_is_head_lamp_active` from `HeadlampLight.Intensity != 0`.
- `handle_head_lamp` calls `apply_head_lamp_settings` when the light turns on. That sets
  cone 2/12, intensity 5 without inverse squared falloff, attenuation radius 4000, falloff
  exponent 10, light function fade distance 0, volumetric scattering 0.1, shadows on, and the
  headlamp's energy drain value 0.1 (it finds `HARDWARE_HeadLamp` only).
- The item selector dims the light while it is open (`set_head_lamp_brightness(1)`) and
  restores it on release (`4000`).
- On a level change with the light on, `handle_level_change` applies the settings again.

## Design

### The lamp on the hand

- `HeadlampMesh`, a `StaticMeshComponent` of `_BP_VRBody`, attached to `VRBodyMesh` at the
  `LeftHand` bone. Mesh `SM_HeadLantern` (the pickup's mesh), no collision, no shadow, hidden by
  default.
- The plugin sets its relative transform from `HeadlampTuning` (`vr_headlamp.hpp`). The plugin
  window's "Headlamp tuning" section changes the values while the game runs, and the lamp moves
  at once. Nothing is saved: the next start uses the code's defaults, so tuned values go into
  the code.

  | Value | Default | Meaning |
  |---|---|---|
  | Location | 9.1, -2.3, -3.1 | cm from the `LeftHand` bone: X forward, Y right, Z up |
  | Pitch, yaw, roll | -8, -84, 0 | Rotation from the `LeftHand` bone, degrees |
  | Scale | 0.3 | Size of the lamp |
  | Light in front of the lamp | 1 | Where the light starts, cm in front of the lamp along the hand's forward axis |
  | Indicator strength | 1 | How much the lamp glows while the light is on |
  | Light in front of the weapon | 5 | Where the light starts while the left hand reaches for a weapon's grip, cm in front of `PlayerCamera` |
  | Light in front of the head | 10 | Where the light starts in head mode, cm in front of `HMDComponent` |
  | Blend curve | 10 | k in the ease-out of the weapon blend (see "The light"); near 0 the blend is linear |

  The plugin turns the light's shadows on, so a light that starts inside the hand or the lamp
  is covered by their shadow. That is why it starts a little in front of the lamp. The section also shows whether
  the light is on, how far it turns toward the weapon, and whether it hangs on the weapon.

- The `LeftHand` bone turns exactly with the left controller while the hand is free: the
  left-hand IK copies `WristOffsetLeft`, which has no rotation of its own. So a fixed rotation
  keeps the lamp facing the controller's forward.

### The lamp's glow and the pickup glint

`SM_HeadLantern` keeps the pickup's material, `Material_HeadLantern_InfraredUnit_Pickup`:

- **Glow as the on indicator.** The material reads its glow (the blue arrow and the stripes)
  from custom primitive data 5, where game pickups put 1. The plugin sets it to the indicator
  strength while the light is on and to 0 while it is off.
- **No glint.** Pickup materials add a glint that sweeps over the item (`MFUNC_PickupGlint`, its
  speed from the `GlintSpeed` parameter, its phase from custom primitive data 4). On the hand it
  looks like a fault. `PickupGlint::stop` gives the mesh's materials dynamic instances with
  `GlintSpeed` 0, which keeps the glint out of sight. The game also has
  `Material_HeadLantern_InfraredUnit_FirstPerson` without the glint, but it was not tried as
  the indicator.
- The VR body's access card (`_BP_AccessCard`, mesh `SM_AccessCard`) gets the same: its
  material, the game's `Material_AccessCard`, has the same glint. The card's Blueprint overrides
  the material with `Material_AccessCard_Admin`, which exists only in the Unreal project, so the
  game draws `Material_AccessCard`.

### When the lamp shows

- New VR body function `UpdateHeadlamp`: shows `HeadlampMesh` when the hacker's inventory has a
  vision unit of any version (`FindItem(HARDWARE_VisionUnit_Base, false, true)`), and hides it
  otherwise.
- BeginPlay calls it after it binds `CustomEvent_BagChanged`. The VR body is spawned again on
  each level change and save load, so this covers them.
- `CustomEvent_BagChanged` calls it after `UpdateQuickConsumables`. So the lamp shows when the
  headlamp is picked up and stays when the infrared unit replaces it.
- Nothing else changes its visibility: the lamp stays visible in the MFD, menus and pauses.

### Switching the light

The game lights `HeadlampLight` only for the headlamp (`HARDWARE_HeadLamp` sets intensity 1500).
The infrared unit does not touch it. So the plugin switches the light itself, for both versions:

- **On or off:** the light is on while the installed vision unit's `IsActivated` is true. The
  plugin finds the unit through the HUD's vision unit button
  (`WIDGET_HardwareButton_VisionUnit.HardwareItem`), which the game keeps up to date on every
  hardware bag change. This replaces today's `HeadlampLight.Intensity != 0` check, which never
  turns on with the infrared unit; it is the same one read per tick.
- **On:** the plugin applies the beam (see "The beam") and applies it again when the game sets
  its own intensity, for example the headlamp's 1500.
- **Off:** intensity 0. The game does the same for the headlamp.
- **Energy drain:** the 0.1 drain value goes to the installed vision unit of either version
  (`EnergyDrainModData` is on `HARDWARE_VisionUnit_Base`), not only to `HARDWARE_HeadLamp`.
- **Night vision:** the infrared unit still starts and ends its own night vision. The plugin
  does not change it.
- **Enemies:** the game's detection timer (an enemy notices the light) belongs to
  `HARDWARE_HeadLamp`, so it does not run with the infrared unit.

### The beam

The game's light function `M_Headlamp_LightFunction` projects the cookie `T_HeadlampCookie`
over the whole cone: a bright centre, two or three soft rings, and a dim spill that fades to
black at the cone's edge. So the cone sets the beam's size and the cookie its shape.

The Core pak replaces the game's cookie with `T_HeadlampCookie_Focused` from
`tools/AssetGen/Resources/Headlamp/` (imported over `/Game/Art/FirstPerson/T_HeadlampCookie`): a
smaller, full-white centre (about 16 % of the radius) over the game's rings at 30 %.
`make_cookies.py` there makes it, and `T_HeadlampCookie_Spot` (centre about 9 %, rings at 15 %),
from the game's cookie in the asset dump.

- **Cookie on:** the plugin keeps the light function's fade distance at the game's 100000. The
  shader fades the cookie toward `DisabledBrightness` (0.5) by
  `saturate((FadeDistance - ViewDistance) / (0.2 * FadeDistance))`, so a fade distance of 0
  hides the cookie everywhere and leaves a flat disc at half brightness.
- **The game's cone:** inner 30, outer 35 degrees (half-angles from the axis). At 30 cm from a
  wall the beam is about 40 cm wide; a 12 degree cone gives a dot of about 13 cm, which shows
  only the cookie's centre.
- **Range falloff, not inverse square:** brightness is `(1 - (d / 5000)^2)^10`, about 90 % at
  5 m and 66 % at 10 m, intensity 2. With the inverse square falloff even 0.5 cd overexposes a
  floor 1.2 m away in the game's exposure, while 10 m away gets 70 times less light: the short
  range of the game's own setting (1500 unitless, about 2.4 cd, radius 1000).
- Shadows on, volumetric scattering 0.1.

All of these are `HeadlampBeam` values (`vr_headlamp_beam.hpp`) in the "Headlamp tuning"
section, including a switch to the inverse square falloff in candela:

| Value | Default |
|---|---|
| Inner cone, outer cone | 30, 35 degrees |
| Cookie | on |
| Inverse square falloff | off |
| Intensity (range falloff, unitless) | 2 |
| Intensity (inverse square, candela) | 0.5 |
| Falloff exponent (range falloff) | 10 |
| Attenuation radius | 5000 cm |
| Volumetric scattering | 0.1 |

`bUseInverseSquaredFalloff` has no setter. `HeadlampBeamLight` changes the intensity units
(unitless for the range falloff, candela for inverse square) through the other value, which
makes the engine recreate the light's render state with the new falloff.

### Aiming the light

- **Free hand:** the plugin attaches `HeadlampLight` to `HeadlampMesh` with a fixed relative
  transform, so it starts at the lamp and points along the left controller's forward vector.
  The engine moves it with the hand; the plugin does nothing per tick.
- **Left hand reaching for a weapon grip:** while
  `HandInteractionLeft.IsChannelingInteractionSource` is true, the hand's
  `ActiveInteractionSource.Type` is `GunOffhandGrip` or `MeleeOffhandGrip`, and
  `InteractionPoseWeight` is above 0, the plugin attaches `HeadlampLight` to `PlayerCamera`,
  "Light in front of the weapon" cm in front of it, so the weapon's shadow does not cover it.
  Its direction turns from the left controller's forward to `PlayerCamera`'s forward (the
  barrel, with the weapon's own pitch, or the right controller for the pipe) by the eased pose
  weight. When the weight is 0 or the hand leaves the grip, the light goes back to the hand.

  The hand's Blueprint (`HandleInteractionSources`) channels the nearest source as soon as the
  hand is near it, with or without the grip button. It makes that source the hand's
  `ActiveInteractionSource`, copies the source's pose into `InteractionPose` and raises
  `InteractionPoseWeight` from 0 at the source's outer distance to 1 at its inner distance.
  Snapped, the weight is 1. So the light points fully along the weapon once the hand is on the
  grip: the gun's barrel with the shotgun's pitch, or the right controller for the pipe.

  The direction is `RLerp` between the `LeftHand` bone's rotation and `PlayerCamera`'s, with the
  light's own roll on top. Its alpha is the pose weight w eased out:
  `(1 - e^(-k w)) / (1 - e^(-k))`, with k the blend curve (default 10). The light turns most of
  the way while the hand is still approaching (63 % at w = 0.1, 92 % at w = 0.25, 99 % at
  w = 0.5) and the last part slowly near the grip. So the light's place jumps to the weapon at once, and its
  direction follows smoothly.

  The source's type tells a weapon grip; the pose does not. The weapons' grips use these poses
  (their anim Blueprints' `CreateInteractionSources`), and `Grab` is also the hand's general
  grab pose:

  | Offhand grip pose (`E_ENUM_VRHandPose`) | Weapons |
  |---|---|
  | `Grab` (4) | Minipistol, Magnum |
  | `AssaultRifleHandguard` (8) | Dusk rifle, shotgun, grenade launcher, ion rifle, plasma rifle, railgun |
  | `SkorpionRifleHandguard` (13) | Skorpion, MagPulse |
  | `PipeGrip` (11), melee grip | Pipe |

  The laser rapier and the sparqbeam have no offhand grip.
- **Hand leaves the grip** (another source, no source, channeling ends, or weight 0): the light
  goes back to the hand once and points along the left controller again. A holster
  ends the channeling too.

  Releasing the grip button while the hand is on the grip runs the hand's `TryRelease`, which
  clears its `ActiveInteractionSource`; the hand's next tick channels the grip again. So the
  light stays on the weapon with its last weight for up to 3 ticks without a weapon grip source.
  Otherwise it would jump to the hand for one tick.
- **When the plugin checks:** the hand's Blueprint changes the source and the weight itself,
  with no event the plugin can hear, and both hands move. So while the light is on the plugin
  reads the hand each tick, and while it blends it sets the light's rotation each tick. While
  the light is off nothing is read.
- The game's detection timer keeps using `PlayerCamera`. It does not need the light's place.

### Head mode

A second mode puts the light on the player's head; the lamp itself stays on the left hand.

- **Where:** the light hangs on the VR body's `HMDComponent`, "Light in front of the head" cm
  in front of it (default 10). UEVR moves `HMDComponent` with the headset (UObjectHook motion
  controller state, hand 2, set in `VRBody::initialize_vr_body`), so the light points where the
  player looks. `UEVRCameraAttachComponent` is where UEVR places its camera, and the headset's
  rotation may be added only when rendering, so it may not turn with the head.
- **Switching:** with the empty left hand at the backpack (`IsReachingBackpack`, no held item),
  press the left grip and keep it held for 1 s. One quick pulse confirms the switch. The grip's
  release then does not switch the vision unit. A shorter press keeps switching the vision unit
  on its release, as before. Moving the hand away from the backpack during the hold cancels it.
  The plugin window's "Switch hand / head" button does the same.
- **In head mode** there is no weapon blend and no weapon mount; the light needs no update per
  tick.
- The mode stays through level changes and save loads. The next start begins in hand mode.

### Plugin structure

The headlamp code moves out of `plugin.cpp` into these files:

| File | Class | What it does |
|---|---|---|
| `vr_headlamp.{hpp,cpp}` | `VRHeadlamp` | Switches the light from the vision unit's `IsActivated` with the plugin's settings and the lamp's glow; places the lamp; holds the mode and the tuning (`HeadlampTuning`). |
| `vr_headlamp_aim.{hpp,cpp}` | `VRHeadlampAim` | Hand mode: the weapon mount while the left hand reaches for a grip, the direction blend, and the release grace. |
| `vr_headlamp_beam.{hpp,cpp}` | `HeadlampBeamLight` | Applies the beam (`HeadlampBeam`): cone, cookie, falloff, brightness, shadows, and the dimmed reach. |
| `vr_headlamp_mounts.{hpp,cpp}` | `HeadlampMounts` | The light's places: on the hand, on `PlayerCamera`, on the head. |
| `vr_headlamp_mode_gesture.{hpp,cpp}` | `VRHeadlampModeGesture` | The 1 s grip hold at the backpack that switches the mode. |
| `vr_headlamp_tuning.{hpp,cpp}` | `VRHeadlampTuning` | The plugin window's "Headlamp tuning" section. |
| `pickup_glint.{hpp,cpp}` | `PickupGlint` | Stops the pickup glint on a mesh: the lamp at its setup, the access card at the level change. |

`VRControllers::haptic_pulse` is shared by the quick consumables and the mode gesture.

`plugin.cpp` keeps the calls: level change, item selector, tick, the left grip (mode gesture) and
the plugin window's section.

## Blueprint changes

`_BP_VRBody`:

- Component `HeadlampMesh` (`StaticMeshComponent`, parent `VRBodyMesh`, socket `LeftHand`,
  mesh `SM_HeadLantern`, collision `NoCollision`, `CastShadow` off, `Visible` off).
- Function `UpdateHeadlamp`, as above.
- BeginPlay: call `UpdateHeadlamp` after binding `CustomEvent_BagChanged`.
- `CustomEvent_BagChanged`: call `UpdateHeadlamp` after `UpdateQuickConsumables`.

The BridgeSDK is generated again so the plugin can reach `HeadlampMesh`.

The Unreal project has no copies of the game's hardware classes or of the lamp's mesh. The
AssetGen generator `HeadlampDummies` makes them in chunk 0, which is never shipped:

| Dummy | Game path | Content |
|---|---|---|
| `ITEM_UpgradeBase` | `/Game/Blueprints/Inventory/` | Empty, parent `ITEM_Base` |
| `ITEM_HardwareBase` | `/Game/Blueprints/Inventory/Items/Hardware/` | Empty, parent `ITEM_UpgradeBase` |
| `HARDWARE_VisionUnit_Base` | `/Game/Blueprints/Inventory/Items/Hardware/` | Empty, parent `ITEM_HardwareBase` |
| `HARDWARE_HeadLamp` | `/Game/Blueprints/Inventory/Items/Hardware/` | Empty, parent `HARDWARE_VisionUnit_Base` |
| `COMP_Inventory` (hand-made dummy) | `/Game/Blueprints/Inventory/` | Gets `FindItem(ItemClass, RequireUnslottable, AnyDerivedClass) -> FoundItem` |
| `SM_HeadLantern` | `/Game/Art/Interactables/Pickups/Hardware/HeadLantern/Meshes/` | The engine's cylinder, 10 cm high. In the game the real mesh loads |

Run it with the editor closed: `tools\AssetGen\GenerateAssets.ps1 -RebuildGen -Only HeadlampDummies`.

## Test plan

- **No headlamp:** no lamp on the hand.
- **Pick up the headlamp:** the lamp shows on the back of the left hand, small, facing forward.
- **Switch on** (HUD button or the gesture): the light starts at the lamp and lights where the
  left controller points as a wide beam with the cookie's bright centre, rings and soft spill,
  with shadows; the lamp's arrow glows. Switch off: the arrow goes dark.
- **No glint:** neither the lamp nor the access card shows the pickup's sweeping glint.
- **Close to a wall:** hold the hand 30 cm from a wall: the beam is about 40 cm wide with a
  brighter centre and soft edges, not a small dot. At 5-10 m it still lights the walls.
- **Point around:** the light follows the left controller only; the right hand's weapon does not
  move it.
- **Two-handed gun:** move the left hand toward the assault rifle's handguard: as soon as the
  hand gets near, the light jumps to the barrel and turns gradually toward the barrel's
  direction, fully once the hand is on the handguard. Move away: it goes back to the hand.
- **Shotgun:** snapped, the light points along the barrel, 15 degrees above the right
  controller's forward.
- **Melee two-handing** (pipe): on the grip, the light points along the right controller.
- **Minipistol and magnum:** left hand on the grip, the light points along the barrel.
- **Without the grip button:** the same as above, with the grip never pressed.
- **Grip and release:** press the grip on the handguard, then release it with the hand still
  there: the light stays on the barrel, with no one-tick jump to the hand.
- **Holster while on the grip:** the light goes back to the left controller's forward.
- **Item selector:** the light dims while it is open and comes back on release.
- **MFD and menus:** the lamp stays visible.
- **Level change, save load, surgery machine:** the lamp and the light stay on the left hand.
- **Infrared unit:** after the upgrade the lamp stays on the hand. Switching the vision unit
  on starts night vision and lights the lamp, with the plugin's settings; off ends both.
- **Infrared unit after a save load** with the unit switched on: the lamp is lit.
- **Tuning:** change a value in the plugin window's "Headlamp tuning" section: the lamp moves at once.
- **Beam tuning:** change a beam value in the same section with the light on: the beam
  changes at once. The inverse square switch changes the falloff without a restart.
- **Head mode:** empty left hand at the backpack, hold the left grip 1 s: one pulse, the light
  moves to the head and points where you look; the vision unit stays as it was. Again: back to
  the hand. A short press there still switches the vision unit.
- **Head mode and weapons:** in head mode a two-handed grip does not move the light.
- **Head mode after a level change:** the light stays on the head.
- **Enemies:** an enemy in front of the player still notices the light (not on the easiest
  difficulty).
