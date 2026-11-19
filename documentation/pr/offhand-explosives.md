# PR draft: Offhand explosives

> **Status: draft for discussion. Nothing in this document is implemented yet.** It describes a
> planned change. When the work is merged, the parts that still hold move into
> `documentation/grenades.md` and `documentation/grenade-path-visualizer.md`, and this file is
> deleted.

- **Branch:** `feature/offhand-explosives`, started from `physical-throw`.
- **Title:** `feat(grenades): take explosives into the offhand from a body slot`

## Summary

The player can hold a weapon in the main (right) hand and, at the same time, an explosive in the
offhand (left hand). The explosive comes from a slot on the VR body. It is thrown physically or
with the aimed throw and its grenade path.

- A new socket on the VR body skeleton marks the slot. When the inventory holds an explosive that
  the slot can offer, its mesh shows there.
- The left hand takes it with the grip. Taking it removes nothing from the inventory. As in the
  game, an explosive leaves the bag only when it is thrown: `RemoveItemCount` runs right before
  `SpawnExplosive`. Letting go of an unarmed explosive changes nothing.
- The left trigger arms it. Releasing the grip throws an armed explosive with the hand's motion
  (physical throw). In the aimed throw, releasing the trigger throws it along the left hand's aim.
- The game never equips the explosive. The plugin holds it from the pickup to the throw. The
  right hand keeps its equipped weapon and can fire it.
- Both hands can hold the same last explosive. When one hand throws it, it disappears from the
  other hand.
- Each hand gets its own grenade path component, attached to its motion controller. This also
  fixes the lag of the path behind the hand while the player moves.
- A new **Explosives** group on the VR options page holds the settings.

## Why the game cannot do this

The game equips one handheld at a time (`COMP_HackerInventory.CurrentEquippedWeapon`). A
grenade is a handheld (`WEAPON_*GrenadeManager_C`): equipping it unequips the gun. Both mod throws
depend on that handheld:

- `VRThrowable` finds the held item through the hand interaction's `WeaponRef`, which is the
  equipped weapon. It arms through `HandlePrimaryAttack`, which calls
  `CurrentEquippedWeapon.Activate`.
- `VRAimedThrow` reads `CurrentEquippedWeapon` directly.

So one explosive at a time can be hot, and only while no gun is equipped. This applies to the
physical throw as well as to the aimed throw. The per-hand state in `VRThrowable` only lets that
one equipped explosive sit in either hand.

The throw itself does not need the handheld. `VRThrowableLaunch` takes one item out of the bag
(`InventoryBag.RemoveItemCount`) and spawns the projectile with that inventory item's
`ITEM_ExplosiveBase.SpawnExplosive`. The game's own inventory throw
(`ITEM_ExplosiveBase.Activate` → `UseConsumable`) also works without an equipped handheld. The
offhand explosive uses this path and never goes through the game's grenade manager.

## Audit of the current code

What the change has to deal with, file by file.

| # | Where | Finding | What this PR does |
|---|---|---|---|
| 1 | [plugin.cpp:1024](../../SystemShockVR/plugin.cpp#L1024) | `VRThrowable::handle_input` is called for the right hand only. `handle_tick` updates both hands. | The left hand's input goes to the new offhand code. |
| 2 | [vr_throwable.cpp](../../SystemShockVR/vr_throwable.cpp) `held` | The held item is `HandInteraction*.WeaponRef`, that is the equipped weapon. | Unchanged for the main hand. The offhand item is held by the plugin. |
| 3 | [vr_throwable.cpp](../../SystemShockVR/vr_throwable.cpp) `start_arming` | Arming calls `HandlePrimaryAttack(true)`. The game's arm montage plays on the pawn's arms, which only the right VR hand copies. | The offhand arms without the game: the plugin marks it armed. |
| 4 | [vr_throwable.cpp](../../SystemShockVR/vr_throwable.cpp) `stop_game_fuse`, `keep_hot` | Both work on the handheld's `FuseTimerHandle` and `ArmTimestamp`. The fuse beep in the hand is the grenade manager's timer. | The offhand keeps its own arm time and plays its own beep. |
| 5 | [vr_throwable_launch.cpp](../../SystemShockVR/vr_throwable_launch.cpp) `throw_item` | One function mixes steps on the handheld (`on_released`, `prepare_hands`, `take_armed_item`, `ArmTimestamp = -1`) with steps on the projectile (spawn, damage, `on_spawned`, body clearance, velocity). | Split it: the handheld steps stay for the main hand, the projectile steps are shared. |
| 6 | [vr_throwable_launch.cpp](../../SystemShockVR/vr_throwable_launch.cpp) `apply_damage_settings` | The damage comes from the handheld's weapon mode (`GetCurrentMode`) and its data table. | The offhand passes the grenade manager of its item's type, which the inventory keeps also when it is not equipped (see "Checked in the game"). |
| 7 | [vr_throwable_profiles.hpp](../../SystemShockVR/vr_throwable_profiles.hpp) | `matches` and `on_released` take the handheld. `matches` finds a profile only while that type's physical throw is on; the aimed throw takes `grenade()` or `proximity_mine()` directly. `initialize_grenade` reads `ArmTimestamp` and `LastFuseBeepTimestamp` from the grenade manager. `on_released` (`stop_hand_beep`) clears that manager's beep timer. | Profiles are still found by the manager. `SpawnedThrowable` carries the two timestamps. The offhand never calls `on_released`: the same manager can be equipped in the main hand, and its beep must keep running. |
| 8 | [vr_aimed_throw.cpp](../../SystemShockVR/vr_aimed_throw.cpp) | One hot grenade or mine (`s_hot_item`, `s_waiting_item`), found through `CurrentEquippedWeapon`. The direction is `PlayerCamera` forward, and the mod attaches `PlayerCamera` to the right hand. `Launch` carries the path's gravity from the profile (`path_gravity_z`), because the mine's hover pulls it down less than gravity. | Per-hand state. The left hand aims with `MotionControllerLeft`. |
| 9 | [vr_projectile_trace.cpp](../../SystemShockVR/vr_projectile_trace.cpp) | One state (`s_active`) and one component (`ExplosiveProjectileTrace`, a child of the VR body root). `_BP_VRBody.ProjectileTrace(StartPosition, ForwardVector, GravityZ)` predicts the path. The start point is computed in `on_pre_engine_tick`, before the pawn moves and before UEVR updates the controllers, so the path lags one frame behind the hand. | Two components on the motion controllers, per-hand state. |
| 10 | [plugin.cpp](../../SystemShockVR/plugin.cpp) left trigger | Holding the left trigger shows the expanded minimap (`VRMinimap::set_expanded`), and the game never sees that trigger. | While the left hand holds an offhand explosive, the left trigger arms it and the minimap does not expand. |
| 11 | [plugin.cpp](../../SystemShockVR/plugin.cpp) left grip | Press: `TryGrab`, energy shield at `RightInnerWristSocket`. Release: battery pack holster and VisionUnit at the backpack, `TryRelease`. | The slot is checked first on press. A release that throws the explosive or lets go of it skips the other release actions. The slot must not overlap the backpack zone. |
| 12 | [vr_throwable_profiles.cpp](../../SystemShockVR/vr_throwable_profiles.cpp) `g_physical_grenade_throw`, `g_physical_mine_throw` | The physical grenade throw is an ImGui switch only. It is not saved. The physical mine throw starts from `proximity_mine_physical_throw` and its ImGui checkbox changes it in memory. | Both become saved options. The ImGui checkboxes stay for testing. |
| 13 | [vr_settings.cpp](../../SystemShockVR/vr_settings.cpp) | `proximity_mine_physical_throw` is in `[mines_grenades]` and has no menu row. The plugin reads it once at start. `kMovedKeys` can only move keys out of `[general]`. | The key gets a row in the new group and moves to `[explosives]`. `kMovedKeys` gets a source section. |
| 14 | [vr_controllers.cpp](../../SystemShockVR/vr_controllers.cpp) | The release velocity, smoothing, speed hold and tracking state already work for both hands. | Used as they are. |
| 15 | [vr_throwable_body_clearance.cpp](../../SystemShockVR/vr_throwable_body_clearance.cpp) | Works per projectile. A mine needs it: `ProximityMineProjectile.EVENT_OnProximityMineHit` ignores only the pawn and attaches the mine to anything else it hits, also the VR body mesh. | Used as it is, for every offhand throw. |
| 16 | [grenades.md](../grenades.md) "Taking a grenade into a hand" | Describes a belly holster that only works with no weapon equipped. It is not implemented. | Replaced by the slot described here. |
| 17 | `SDK/GrenadeProjectile_Base_classes.hpp` | `FuseBeepSoundCue`, `MinFuseBeepDuration`, `MaxFuseBeepDuration` and `DetonationTimer` are on the projectile class, not on the grenade manager. | The offhand beep reads them from the class default object of the item's `ProjectileClass`. |

## Design

### Terms

- **Main hand:** the right hand. It holds the equipped weapon, as now.
- **Offhand:** the left hand.
- **Slot:** the place on the VR body where the offhand takes an explosive.
- **Slot explosive:** the explosive type the slot offers right now.
- **Held explosive:** the inventory item the offhand took out of the bag.

Left-handed play is not part of this PR. The new code takes the hand as a parameter
(`VRHand`), so the roles can be swapped later.

### The slot

The slot is a new socket on `_CH_Hacker_Rig_Skeleton`, added in the editor. Proposed name:
`ExplosiveSlotSocket`. The position is open (question 2); it must stay clear of the backpack
zone, where a left grip release toggles the VisionUnit.

- The hand reaches the slot when `HandInteractionLeft.IsReachingSocket(ExplosiveSlotSocket,
  kSlotReach)` is true, as for the other body gestures. Proposed `kSlotReach`: 10 cm.
- `_BP_VRBody` gets a mesh component on that socket that shows the slot explosive.

### When the slot shows an explosive

The slot shows the mesh of the slot explosive when all of these are true:

1. The option **Offhand Explosives** is on.
2. The game state is Citadel Station: not cyberspace, pseudospace, a menu or a cutscene. The pawn
   is alive.
3. The MFD is closed.
4. The left hand holds no offhand explosive.
5. The inventory has at least one explosive that the slot can offer (see the next section).

Otherwise the slot is empty. The plugin checks this every tick and changes the mesh only when the
result changes.

The slot counts every item of a type, also one that the main hand has equipped or armed. So even
with one grenade left, the main hand can equip it and the offhand can take it from the slot. Both
hands then show the same grenade. Whichever hand throws it first takes it out of the bag, and it
disappears from the other hand (see "When the type runs out" and "Main hand and offhand
together").

### Which explosive the slot offers

The slot offers one type at a time: the first type in the priority list that the inventory has.
The types are the four subclasses of `ITEM_ExplosiveBase`:

| Key | Item class |
|---|---|
| `frag` | `ITEM_FragGrenade_C` |
| `emp` | `ITEM_EMPGrenade_C` |
| `gas` | `ITEM_GasGrenade_C` |
| `mine` | `ITEM_ProximityMine_C` |

The default priority is `frag, emp, gas, mine`. The frag grenade is the general-purpose
explosive; the mine comes last because it is placed rather than thrown at a target.

The priority can be changed in two places:

- **The list**, file only: `slot_priority` in `[explosives]` of `system_reshock_vr_config.ini`.
  The keys above in any order, separated by commas. A type that is not listed is never offered,
  so `slot_priority = frag` makes the slot offer frag grenades only. Unknown keys are ignored and
  logged. An empty or broken list falls back to the default.
- **The first type**, on the VR options page: **Preferred Explosive**. `LIST ORDER` uses the list
  as it is. `FRAG`, `EMP`, `GAS` or `MINE` puts that type first and keeps the others in list
  order. A type that is not in the list stays out.

When the first type runs out, the slot shows the next one at once.

### Picking up and letting go

The offhand explosive stays in the bag until it is thrown, as an equipped explosive does in the
game. The game takes a grenade out of the bag only inside `ThrowExplosive`, in the same call that
spawns the projectile, and the projectile saves itself until it detonates (`ShouldSaveActor`).
So a save, also an autosave, always finds the explosive either in the bag or in the world.

**Picking up.** The left grip press takes the slot explosive when the slot shows one, the left
hand reaches the slot, and the left hand is empty: it holds no grab component, no weapon and no
handheld consumable. Then the plugin:

1. stores the grenade manager of that type. The inventory keeps one manager per type, equipped or
   not. The manager gives the type's count (`GetTotalConsumableItemCount`) and the stack to take
   from (`GetBestSlottedItemToConsume`);
2. tells the VR body to show the type's mesh in the left hand and hides the slot mesh.

Nothing leaves the bag: the MFD grid, the hotbar and every count stay as they are. The plugin
keeps no item of its own. The manager belongs to the inventory, so the garbage collector keeps it.

The pickup runs before `TryGrab` and the other left grip press actions. When it takes an
explosive, those do not run.

**Letting go.** Releasing the left grip with an unarmed explosive, at the slot or anywhere else,
empties the hand: the plugin hides the hand mesh and forgets the manager. The inventory does not
change, so nothing has to be put back and nothing can fail.

**When the type runs out.** Every tick, the plugin reads the held type's count from its manager.
At 0 the explosive disappears from the left hand, also when it is armed; its beep and its path
stop. This happens when the main hand throws the last one, or when the player takes the last
stack out in the MFD.

**Automatic let-go.** The left hand lets go the same way, disarmed first when the explosive is
armed, when:

- the MFD opens, as the game holsters the main hand's weapon then;
- the level changes or the game state leaves Citadel Station (cyberspace, pseudospace, menus);
- the pawn dies;
- the option **Offhand Explosives** is turned off;
- the VR body is created again, or the plugin unloads (hot loader swap).

### Holding, arming and the fuse

- The left grip holds the explosive. The hand mesh follows `MotionControllerLeft`.
- **Left trigger, unarmed:** arms it. The plugin stores the arm time (the play time, as
  `ArmTimestamp` uses). There is no arm animation: the game's arm montage plays on the arms that
  only the right hand copies.
- **Left trigger, armed:** disarms it. It stays in the hand.
- An armed grenade is hot and has no countdown, as in the main hand. The plugin plays the
  projectile class's `FuseBeepSoundCue` at the left hand every `MaxFuseBeepDuration` (0.4 s), the
  slowest rhythm of the game's beep. A mine has no beep.
- The left trigger does not reach the game and does not expand the minimap while the left hand
  holds an explosive.

### Throwing

The throw mode comes from the options: **Physical Grenade Throw** for grenades and **Physical Mine
Throw** for mines. It applies to both hands.

**Physical throw.** Releasing the left grip with an armed explosive throws it, exactly as the main
hand does: the left hand's velocity relative to the pawn, the profile's speed curve, the pawn's
share, and the tracking check. When the hand is not tracked at the release, the explosive is
disarmed and the hand lets go of it, because the open hand cannot keep it.

**Aimed throw.** The left trigger press arms the explosive and shows the grenade path from the
left hand. Releasing the trigger throws it from the hand along the left motion controller's
forward direction, at the item's `ThrowSpeed`. Releasing the grip while it is armed disarms it,
and the hand lets go of it; it is not thrown.

**The throw itself** uses the shared projectile steps of `VRThrowableLaunch` (finding 5). The
item leaves the bag here, in the order of the game's `ThrowExplosive`:

1. `GetBestSlottedItemToConsume` on the held type's manager gives the stack. `stack.GetBag()` and
   `bag.RemoveItemCount(stack, 1, &removed)` take one item out;
2. `removed.SpawnExplosive(transform at the left hand, pawn)`;
3. the damage settings, with `apply_damage_settings` on the type's grenade manager;
4. the profile's `on_spawned`: for grenades `InitializeGrenade(arm time = now, last beep time,
   false, GetContactDamageFromSpeed(speed))`, so the grenade gets its full `DetonationTimer` from
   the throw; for the mine `InitializeProximityMine` and its spin;
5. `ThrowBodyClearance::begin` and the launch velocity;
6. the plugin hides the hand mesh. When items of the type are left, the slot shows it again.

When the stack is empty at the throw, nothing is thrown and the hand lets go. The count check
every tick makes this rare.

### Main hand and offhand together

- The right hand keeps its weapon and fires it with the right trigger while the left hand holds an
  explosive.
- The right hand can still equip a grenade from the item selector. Then both hands can hold a hot
  explosive at once. Each has its own beep, its own grenade path and its own throw.
- **Both hands can hold the same last item.** Each throw takes one item out of the bag, so with
  two or more left, both hands keep theirs after one throw. When the last one is thrown:
  - **by the offhand:** the bag has none of the type left, and the game unequips the main hand's
    grenade, as it does when the last stack is taken out in the MFD (open question 1);
  - **by the main hand:** the main hand draws nothing new, as now (`prepare_hands` cycles to the
    next weapon). The offhand's count check sees 0 and the explosive disappears from the left
    hand.
- While the left hand holds an explosive, the left grip is held, so the left grip press gestures
  (energy shield, grab) cannot start.

### Input of the left hand

| State | Left grip press | Left grip release | Left trigger press | Left trigger release |
|---|---|---|---|---|
| Empty, at the slot, slot shows an explosive | picks it up | as now | as now (minimap) | as now |
| Empty, elsewhere | as now | as now | as now | as now |
| Holding, unarmed | – | lets go of it | arms it | – |
| Holding, armed, physical throw | – | throws it | disarms it | – |
| Holding, armed, aimed throw | – | disarms it and lets go | – | throws it |

"As now" means the current gestures in `plugin.cpp` run unchanged.

### The grenade path for both hands

The path in the VR body moves to one Niagara component per hand:

- `_BP_VRBody` gets `ExplosiveProjectileTraceLeft` and `ExplosiveProjectileTraceRight`, children
  of `MotionControllerLeft` and `MotionControllerRight`. The current `ExplosiveProjectileTrace`
  goes.
- `NS_ProjectileTrace` uses local space (emitter property Local Space on), so the ribbon moves
  with its component.
- `StartProjectileTrace(Hand)`, `ProjectileTrace(Hand, StartPosition, ForwardVector, GravityZ)` and
  `StopProjectileTrace(Hand)` work on that hand's component. `ProjectileTrace` turns the path
  points into the component's space (`InverseTransformLocation`) before
  `SetNiagaraArrayVector`.
- `VRProjectileTrace` keeps one state per hand. It sends `ViewPosition` in the component's space,
  because the width module compares it with the particle positions.

The start of the path is now the controller itself, so it no longer lags behind the hand. The
rest of the path is still computed one frame early. That error grows with the distance, but
stays small.

### VR options: the Explosives group

A new group header **Explosives** on the VR options page, after Cyberspace. All rows are stored
in `[explosives]` of `system_reshock_vr_config.ini`.

| Widget | Kind | Label | Setting name | Values | Default |
|---|---|---|---|---|---|
| `WIDGET_ListCategoryHeader_Explosives` | header | Explosives | | | |
| `OPTION_VR_OffhandExplosives` | toggle | Offhand Explosives | `offhand_explosives` | | on |
| `OPTION_VR_PreferredExplosive` | choice | Preferred Explosive | `slot_preferred` | LIST ORDER, FRAG, EMP, GAS, MINE | LIST ORDER (0) |
| `OPTION_VR_PhysicalGrenadeThrow` | toggle | Physical Grenade Throw | `grenade_physical_throw` | | on |
| `OPTION_VR_PhysicalMineThrow` | toggle | Physical Mine Throw | `proximity_mine_physical_throw` | | on |
| `OPTION_VR_GrenadePath` | toggle | Grenade Path | `show_grenade_path` | | on |

- **Offhand Explosives:** off hides the slot and the left hand lets go of a held explosive.
- **Physical Grenade Throw:** off uses the aimed throw for grenades in both hands. This replaces
  the ImGui switch as the stored value. The "Physical grenade throw" checkbox in the plugin window
  stays for testing; it changes the value in memory and does not save it.
- **Physical Mine Throw:** the existing key, moved from `[mines_grenades]` to `[explosives]`.
  Off uses the aimed throw for mines in both hands. Apply sets the value in memory, so no restart
  is needed. The "Physical mine throw" checkbox in the plugin window stays for testing, as for
  grenades.
- **Grenade Path:** off hides the path of the aimed throw, for grenades and mines.
- `slot_priority` (see above) is file only and has no row. `VRSettings` adds it with its default
  when it is missing, like the other file-only keys.

Each row needs an entry in `ListEntries` in
`tools/AssetGen/Source/AssetGen/Private/MenuGen/MenuGenModWidgets.cpp`, a run of
`GenerateAssets.ps1 -Only Menu -Overwrite` and `Generate.ps1`, and a binding in
`vr_options_sync.cpp` with a new `IniSectionStore` for `[explosives]`. The plugin reads the values
when it uses them, so Apply needs no extra step.

## Work split

**Editor and Blueprint work (user):**

1. `ExplosiveSlotSocket` on `_CH_Hacker_Rig_Skeleton`.
2. `_BP_VRBody`: the slot mesh component on the socket, and a left hand mesh component on
   `MotionControllerLeft`, with functions for the plugin to set or clear their meshes. A hand pose
   for holding.
3. `_BP_VRBody`: the two path components and the `Hand` parameters (see above).
4. `NS_ProjectileTrace`: Local Space on.
5. Package and deploy the Core pak.

**Plugin work:**

1. Regenerate the BridgeSDK (`tools\UEVRBridgeGen\Generate.ps1`) after the Blueprint changes.
2. Split `VRThrowableLaunch::throw_item` into the handheld steps and the shared projectile steps.
   `SpawnedThrowable` carries the arm and beep times instead of reading them from the manager.
3. New `vr_explosive_slot.{hpp,cpp}`: the slot's visibility, the priority list and the slot mesh.
4. New `vr_offhand_explosive.{hpp,cpp}`: pickup, holding, arming, the beep, the throws, letting
   go and the count check.
5. `VRAimedThrow` and `VRProjectileTrace` per hand.
6. `plugin.cpp`: the left hand's input goes to the offhand code first; the left trigger is muted
   and the minimap stays small while the hand holds an explosive.
7. `VRSettings`: `[explosives]` getters, `kMovedKeys` with a source section, `slot_priority` as a
   file-only key.
8. The options rows (generator, BridgeSDK, `vr_options_sync.cpp`).
9. Docs: `grenades.md` (slot, offhand, the belly holster text goes), `grenade-path-visualizer.md`
   (two components, local space), `vr-options-menu.md` (the new group).

Every new file stays under 300 lines and every function under 50, as `architecture.md` says.

## Test plan

Automatic tests in `tests/features/offhand-explosives/`, with the save
`test-save_offhand-explosives` (a level with a gun equipped and frag, EMP and mine items in the
inventory). The simulator has a grip and a trigger on both controllers, which is all this needs.

| Check | How it is measured |
|---|---|
| The slot shows the first type of the priority list | The slot mesh component's mesh. |
| The slot is empty with no explosives, with the MFD open, and with the option off | The same. |
| Pickup and letting go change no count; a throw removes one | `COMP_Inventory.GetItemCount` of the class, before and after each step. |
| One grenade left, in both hands: a throw by either hand empties the other | `CurrentEquippedWeapon` and the left hand mesh after the throw. |
| The gun stays equipped while the left hand holds the explosive | `CurrentEquippedWeapon`. |
| A physical throw spawns the projectile at the left hand | The new projectile's location next to `MotionControllerLeft`. |
| An aimed throw goes along the left hand's aim | The projectile's velocity direction against the controller's forward. |
| The path starts at the left hand while the player walks and turns | The path component's first point against the controller, over several ticks. |
| Two hot explosives at once | A right-hand grenade and a left-hand grenade armed together; two projectiles. |
| Automatic let-go when the MFD opens | The left hand holds nothing; the item count is unchanged. |
| `slot_priority` and Preferred Explosive change the offered type | The slot mesh after each change. |

By hand in the headset: the slot position and reach, the hand pose, the beep in the left hand, and
how the path looks.

## Checked in the game

Tested with the UEVR MCP tools in the Steam build, on 2026-11-18, with an EMP grenade equipped
and 10 frag grenades in one stack.

- **The inventory keeps one grenade manager per type**, as an object of `COMP_HackerInventory`,
  equipped or not: `WEAPON_FragGrenadeManager_C`, `..._EMP...`, `..._Gas...` and
  `WEAPON_ProximityMineManager_C`. On the unequipped frag manager, `GetCurrentMode` returned the
  full weapon mode (`DMG_Explosive`, damage 200, armour penetration 50), and
  `GetBestSlottedItemToConsume` returned the frag stack.
- **The hotbar holds the manager, not the stack.** `COMP_Hotbar.HotbarSlots` had the frag
  manager in its last slot.
- **One item out and back:** `RemoveItemCount(stack, 1)` gave a new item with `Count` 1 and left
  9 in the stack. `COMP_HackerInventory.AddItem` of that item returned true and merged it: the
  stack was 10 again, in the same grid cell.
- **The last items out and back:** `RemoveItemCount(stack, 10)` returned the stack object itself,
  moved out of the bag. The grid cell was empty and the frag manager left the hotbar.
  `AddItem` of it put it back into the same grid cell with 10 items, and the manager came back
  into the same hotbar slot.
- **The equipped type's last stack, taken in the MFD:** with an explosive equipped and the MFD
  open, picking up the last stack of that type from its inventory cell makes the equipped
  explosive disappear from the hand. The game unequips a handheld whose items are gone. When the
  stack goes back into the grid, the explosive comes back into the hand. Handheld consumables
  probably behave the same; not tested.
- **Opening the MFD holsters the equipped weapon or explosive**, so the hand is empty. In the MFD
  the player can still equip one through an item's context menu. The game does not arm a grenade
  while the MFD is open (`HandlePrimaryAttack`), so an armed grenade cannot lose its items there.
  The left hand letting go of its explosive when the MFD opens matches this.

## Open questions

1. **The main hand's grenade after an offhand throw of the last item.** Picking up the last stack
   in the MFD unequips the main hand's explosive. Does `RemoveItemCount` from the plugin do the
   same, or does the plugin have to holster the main hand (`ToggleWeaponEquipState` or
   `CycleEquippedWeapon`)? Check in the game.
2. **Slot position** on the skeleton (left hip, belly, chest) and the reach distance.
3. **Slot mesh:** the item's display mesh (`ITEM_ConsumableBase.GetDisplayProperties`) or the
   projectile's mesh (`GrenadeMesh`)? Should the slot show how many are left?
4. **A "last thrown" choice** for Preferred Explosive, which offers the type the player threw
   last?
5. **Arming feedback in the offhand:** a sound or a haptic pulse when the explosive arms, since
   there is no arm animation?
