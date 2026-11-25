# PR draft: Interaction source types and generic names

> **Status: done and tested in the game.** The Blueprint changes are made, cooked and checked
> in the bytecode. The repository steps are in the commit named below. Left from the "Test plan":
> the pipe power swing with the other hand on a lever.
> When the work is merged, this file is deleted.

- **Branch:** `feature/quick-consumables`, before the quick consumables
- **Commit:** `refactor(vrbody): name interaction sources by type, not by weapon`

## Summary

A hand can snap to more than a weapon's handguard: levers, power stations, and soon the quick
consumables on the VR body. The names in the VR body and the hand interaction still say
"weapon" (`WeaponInteractionSources`, `ActiveWeaponInteractionSource`, ...), and the VR body
keeps weapon sources and world sources in two arrays.

This PR:

- gives every interaction source a type that says what it belongs to
  (`_ENUM_InteractionSourceType`);
- keeps all sources in one VR body array, `InteractionSources`, and finds or removes them by
  type;
- renames the weapon-named variables and functions to generic names.

Behaviour stays the same, except for two bug fixes (see "Bugs fixed on the way").

## Current state

### The enum

`_ENUM_InteractionSourceType` today. The value is the position; the internal name is what pins
and defaults store.

| Value | Internal name | Display name | Set by |
|---|---|---|---|
| 0 | `NewEnumerator0` | `Grip` | The gun anim BPs: `GetInteractionSources` calls `_BP_InteractionSource.Init(0, ...)`. DuskRifle, Cybergun, DiscLauncher, Nova, GrenadeLauncher, MagPulse, Magnum, MiniPistol, IonRifle, PlasmaRifle, Railgun, Shotgun, Skorpion. |
| 1 | `NewEnumerator2` | `OffhandWeaponGrip` | `ANIMBP_Pipe` (`Init(1, ...)`), and the class default of `_BP_LeverInteractionSourceComponent`. |
| 2 | `NewEnumerator1` | `Trigger` | The class default of `_BP_PowerStationInteractionSourceComponent`. |

The type says how the hand interacts more than what the source is, and two different things
share value 1. `IsSnappable` already says whether the hand snaps.

### Where the type is read

| Where | What |
|---|---|
| `_BP_VRBody.IsTwoHandingWeapon` | True when the main hand holds a weapon and the other hand's `ActiveWeaponInteractionSource.Type == 1`. The plugin calls it in `UEVRPlugin::try_melee` to choose the power swing. |
| `_BP_InteractionSourceComponent.GetInteractionSourceParams` | Returns `Type = 0` (a constant), not `this.Type`. |
| `_BP_InteractionSourceComponent.InitInteractionSource` | Copies `Type` from the `_BP_InteractionSource` object. |

### The two arrays in `_BP_VRBody`

| Array | Filled by | Emptied by |
|---|---|---|
| `WeaponInteractionSources` | `CreateWeaponInteractionSourceComponents` (from `ChangeEquippedWeapon`). It adds a `_BP_InteractionSourceComponent` per `_BP_InteractionSource` that the weapon's anim BP returns, attached to `MotionControllerRight`. | `DestroyAllWeaponInteractionSources` (from `CreateWeaponInteractionSourceComponents` and `HolsterWeapon`). It destroys each source, its two collision spheres, and clears the array. |
| `WorldInteractionSources` | `_BP_GrabEnablingComponent.CreateLeverInteractionSource` and `CreatePowerStationInteractionSource`, with `Array_AddUnique`. The source component is on the world actor. | Never cleared. `GetNearestWeaponInteractionSource` removes an entry when it is no longer valid. |

`GetNearestWeaponInteractionSource` loops over both arrays, one after the other, and returns
the nearest enabled source within its `OuterInteractionDistance`.

### Weapon-named members and their users

| Member | Kind | Used in |
|---|---|---|
| `_BP_VRBody.WeaponInteractionSources` | variable | `_BP_VRBody`: `CreateWeaponInteractionSourceComponents`, `DestroyAllWeaponInteractionSources`, `GetNearestWeaponInteractionSource`, `HolsterWeapon` |
| `_BP_VRBody.WorldInteractionSources` | variable | `_BP_VRBody.GetNearestWeaponInteractionSource`, `_BP_GrabEnablingComponent` (both `Create...InteractionSource`) |
| `_BP_VRBody.GetNearestWeaponInteractionSource` | function | `_BP_HandInteractionComponent.HandleWeaponInteractionSources` |
| `_BP_VRBody.DestroyAllWeaponInteractionSources` | function | `_BP_VRBody`: `CreateWeaponInteractionSourceComponents`, `HolsterWeapon` |
| `_BP_HandInteractionComponent.ActiveWeaponInteractionSource` | variable | `_BP_HandInteractionComponent`: `HandleWeaponInteractionSources`, `IsChannelingSnappableSource`, `TryGrab`, `TryRelease`. `_BP_VRBody.IsTwoHandingWeapon`. Plugin: `vr_quick_consumables.cpp` (uncommitted). |
| `_BP_HandInteractionComponent.IsChannelingWeaponSource` | variable | `_BP_HandInteractionComponent`: event graph (tick), `HandleEventWeaponDrawn`, `HandleEventWeaponHolstered`, `HandleWeaponInteractionSources`, `IsChannelingSnappableSource`. `_BP_ExplosivesHandlerComponent.CanTakeFromSlot`. AssetGen: `ExplosivesHandlerSlot.cpp`. |
| `_BP_HandInteractionComponent.HandleWeaponInteractionSources` | function | `_BP_HandInteractionComponent` event graph (tick). `documentation\explosives.md`. |

These names are already generic and stay: `IsSnappedToInteractionSource`,
`IsChannelingSnappableSource` (used by `_CH_Hacker_Rig_Skeleton_AnimBlueprint`) and
`CreateWeaponInteractionSourceComponents` (it does create weapon sources).

### Bugs fixed on the way

1. **A lever counts as a two-handed weapon grip.** The lever's type is 1, the same as the pipe's
   offhand grip. With the pipe in the main hand and the other hand at a lever (near it or
   snapped to it), `IsTwoHandingWeapon` is true, and the plugin plays the power swing.
2. **`GetInteractionSourceParams` always returns type 0.** Nothing calls it today, so nothing
   breaks yet.

A smaller issue in the same function: `GetNearestWeaponInteractionSource` removes an invalid
entry inside a forward index loop, so the entry after it is skipped for that call. The new
function loops backwards.

## Target

### The enum

Rename the three existing entries; keep their values and internal names, so every pin and
default keeps its value. Add the new entries at the end.

| Value | Internal name | Display name | Set by |
|---|---|---|---|
| 0 | `NewEnumerator0` | `GunOffhandGrip` | The gun anim BPs (unchanged, they pass 0). |
| 1 | `NewEnumerator2` | `MeleeOffhandGrip` | `ANIMBP_Pipe` (unchanged, passes 1). |
| 2 | `NewEnumerator1` | `PowerStation` | `_BP_PowerStationInteractionSourceComponent` default (unchanged). |
| 3 | new | `Lever` | `_BP_LeverInteractionSourceComponent` default: change from 1 to `Lever`. |
| 4 | new | `QuickMedipatch` | The medipatch source on the VR body (see `quick-consumables.md`). |
| 5 | new | `QuickBattery` | The battery pack source on the VR body. |

`_BFL_VRUtils` gets a pure function `IsWeaponInteractionSourceType(Type) -> bool`: true for
`GunOffhandGrip` and `MeleeOffhandGrip`. A new weapon type is then added in one place.

### Renames

| Asset | Old | New |
|---|---|---|
| `_BP_VRBody` | `WeaponInteractionSources`, `WorldInteractionSources` | `InteractionSources` (one array) |
| `_BP_VRBody` | `GetNearestWeaponInteractionSource` | `GetNearestInteractionSource` |
| `_BP_VRBody` | `IsTwoHandingWeapon` | `IsTwoHandingMeleeWeapon`: it is only true for a melee weapon's offhand grip, and its only caller is the plugin's melee swing. |
| `_BP_HandInteractionComponent` | `ActiveWeaponInteractionSource` | `ActiveInteractionSource` |
| `_BP_HandInteractionComponent` | `IsChannelingWeaponSource` | `IsChannelingInteractionSource` |
| `_BP_HandInteractionComponent` | `HandleWeaponInteractionSources` | `HandleInteractionSources` |

### New and changed functions in `_BP_VRBody`

| Function | What it does |
|---|---|
| `AddInteractionSource(Source)` | `Array_AddUnique` into `InteractionSources`. The only way in. |
| `GetInteractionSourcesOfTypes(Types: Array) -> Array` | Const, not pure: a pure node runs again for every node that reads it, and a `For Each Loop` reads its array on every step. A `For Each Loop` over `InteractionSources` adds each element to a local array when `Is Valid` and `Types` contains its `Type`. It removes nothing. For queries such as "the quick consumables" (`[QuickMedipatch, QuickBattery]`). |
| `DestroyInteractionSourcesOfTypes(Types: Array)` | Loops `InteractionSources` backwards. For each source whose type is in `Types`: destroys its `WristCollisionSphere`, `SourceCollisionSphere` and the source, and removes it. Only for sources the VR body owns: never pass `Lever` or `PowerStation`, whose components are on world actors. |
| `CreateWeaponInteractionSourceComponents` | Calls `DestroyInteractionSourcesOfTypes([GunOffhandGrip, MeleeOffhandGrip])` first, then adds each new source with `AddInteractionSource` instead of `Array_Add`. |
| `HolsterWeapon` | Calls `DestroyInteractionSourcesOfTypes([GunOffhandGrip, MeleeOffhandGrip])`. |
| `DestroyAllWeaponInteractionSources` | Deleted. Its two callers call `DestroyInteractionSourcesOfTypes` instead. |
| `GetNearestInteractionSource(MotionController, OutSource, Distance)` | One backwards loop over `InteractionSources`: removes invalid entries, and keeps the nearest enabled source within its `OuterInteractionDistance` (and under 100). No type has priority: as with the two loops now, the nearest source wins. Only an exact tie differs: `GetNearestWeaponInteractionSource` keeps the weapon source, the backwards loop keeps the later entry. |
| `IsTwoHandingMeleeWeapon` | Reads `OtherHandInteractable.ActiveInteractionSource.Type == MeleeOffhandGrip`. |

### Other Blueprints

| Asset | Change |
|---|---|
| `_BP_InteractionSourceComponent` | `GetInteractionSourceParams` returns `this.Type`. |
| `_BP_LeverInteractionSourceComponent` | Class default `Type = Lever`. |
| `_BP_GrabEnablingComponent` | `CreateLeverInteractionSource` and `CreatePowerStationInteractionSource` call `VRBodyRef.AddInteractionSource`. |
| `_BP_ExplosivesHandlerComponent` | `CanTakeFromSlot` reads `IsChannelingInteractionSource`. The asset is generated: change the generator and regenerate it (see below). |

## Steps

### In the editor

1. **Enum.** Rename the display names of the three entries and add `Lever`, `QuickMedipatch`,
   `QuickBattery` at the end. Do not delete or reorder entries.
2. **`_BFL_VRUtils`.** Add `IsWeaponInteractionSourceType`.
3. **`_BP_InteractionSourceComponent`.** Fix `GetInteractionSourceParams`.
   **`_BP_LeverInteractionSourceComponent`.** Set the class default `Type = Lever`.
4. **`_BP_HandInteractionComponent`.** Rename the two variables and the function (right-click,
   Rename, so the editor updates the references). Compile and save.
5. **`_BP_VRBody`.**
   1. Add `InteractionSources` and the new functions.
   2. Replace every use of `WeaponInteractionSources` and `WorldInteractionSources`, then delete
      both variables.
   3. Rename `GetNearestWeaponInteractionSource` and replace its body with the single loop.
   4. In `CreateWeaponInteractionSourceComponents` and `HolsterWeapon`, call
      `DestroyInteractionSourcesOfTypes` with the two weapon types, then delete
      `DestroyAllWeaponInteractionSources`.
   5. Rename `IsTwoHandingWeapon` to `IsTwoHandingMeleeWeapon` and change its check. Compile
      and save.
6. **`_BP_GrabEnablingComponent`.** Use `AddInteractionSource`. Compile and save.
7. **Find references.** Search all Blueprints for the old names (Find in Blueprints, all
   assets). Nothing may be left, also not in `_BP_ExplosivesHandlerComponent` and
   `_CH_Hacker_Rig_Skeleton_AnimBlueprint`.

### In the repository

1. **AssetGen.** In `tools\AssetGen\Source\AssetGen\Private\ExplosivesHandlerGen\ExplosivesHandlerSlot.cpp`,
   `IsChannelingWeaponSource` becomes `IsChannelingInteractionSource`. Rebuild the editor target
   and regenerate `ExplosivesHandler` with `-Overwrite`. Without this, the next run of the
   generator brings the old name back and the asset no longer compiles.
2. **BridgeSDK.** Run `tools\UEVRBridgeGen\Generate.ps1`. `_ENUM_InteractionSourceType`,
   `_BP_VRBody`, `_BP_HandInteractionComponent` and `_BFL_VRUtils` change.
3. **Plugin.**
   - `vr_quick_consumables.cpp`: `ActiveWeaponInteractionSource()` becomes
     `ActiveInteractionSource()`.
   - With the types in place, the quick consumables can identify their sources by
     `Type()` (`QuickMedipatch`, `QuickBattery`) instead of component tags. The kind table then
     holds the type instead of the tag, and the Blueprint part of `quick-consumables.md` needs no
     tags.
   - `plugin.cpp`, `UEVRPlugin::try_melee`: `g_vr_body->IsTwoHandingWeapon()` becomes
     `IsTwoHandingMeleeWeapon()`. The plugin no longer compiles until this is done.
   - Build the plugin.
4. **Documentation.**
   - `documentation\explosives.md`, "The hand interaction hooks": `HandleWeaponInteractionSources`
     becomes `HandleInteractionSources`.
   - `tools\UEVRBridgeGen\README.md`: the example uses `GetNearestWeaponInteractionSource`.
   - `documentation\pr\quick-consumables.md`: the names and the arrays in "Step 1".
5. **Package and check.** Package the Core pak, export the bytecode of the changed assets and
   search it for `WeaponInteractionSource`, `WorldInteractionSources` and
   `IsChannelingWeaponSource`. Nothing may be found.

## Test plan

- **Gun handguard:** with the assault rifle, snap the left hand to the handguard. It snaps and
  aims as before. A pistol's offhand grip the same.
- **Pipe:** two-handed swing with the left hand on the pipe gives the power swing.
- **Lever with the pipe:** pipe in the right hand, left hand snapped to a lever: a swing is the
  fast attack, not the power swing (bug 1).
- **Lever and power station:** both still work.
- **Weapon change:** draw a rifle, then holster it. Read `_BP_VRBody.InteractionSources` with the
  UEVR MCP tools: the rifle's sources are gone, the lever and power station sources nearby stay.
- **Explosive slot:** the left hand takes an explosive from the hip slot, and not while it is
  near the rifle's handguard.

## Open questions

1. **`TryInteract` every tick.** `HandleInteractionSources` still calls the active source's
   `TryInteract` every tick, while near and while snapped. A separate `TickInteract` for that,
   with `TryInteract` kept for a deliberate use, would let the quick consumables use
   `TryInteract` as first proposed. It changes the lever and power station sources, so it is not
   part of this PR.
2. **A `None` type.** A new `_BP_InteractionSourceComponent` gets type 0 (`GunOffhandGrip`) by
   default. A `None` entry would need value 0 and would change every value, so this plan does not
   add one. Every place that creates a source sets the type.
