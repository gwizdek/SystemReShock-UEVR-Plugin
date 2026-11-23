# Offhand explosives: preparation before `_BP_ExplosivesHandlerComponent` is generated

> **Status: working checklist for `offhand-explosives-bp-plan-handler.md`.** It lists what to do in
> the editor project before Claude generates `_BP_ExplosivesHandlerComponent` (Step A of that
> plan). Delete this file when the work is done.

## Short answer

**No new functions or variables are needed in other Blueprints before the generation.** Every
member that the component uses already exists and is public. "What the component uses" below lists
them, checked in the project files.

The members that point **to** the component can only be made after it exists:
`_BP_HandInteractionComponent.ExplosivesHandler`, the two components in `_BP_VRBody` and the anim
BP's `LeftExplosivesHandler`. They belong to Steps B to D, after the generation.

## Order of the work

| # | Who | What |
|---|---|---|
| 1 | You | The preparation below. |
| 2 | Claude | A new AssetGen generator, `ExplosivesHandler`, creates `/Game/Mods/VRBody/_BP_ExplosivesHandlerComponent` as Step A describes. |
| 3 | You | Steps B to E of `offhand-explosives-bp-plan-handler.md`: the hooks in `_BP_HandInteractionComponent`, the components and wiring in `_BP_VRBody`, the anim BP, then deleting the old members. |
| 4 | You, then Claude | Step 6: package and deploy. Claude regenerates the BridgeSDK and tests in the game. |

## Preparation (you)

1. **Compile `_BP_HandInteractionComponent` and `_BP_VRBody` without errors, then Save All.** The
   generator loads both classes to find the members it calls. A Blueprint that does not compile
   can hide them.
2. **Leave the Step 4 members in `_BP_HandInteractionComponent` as they are:** `HeldExplosive`,
   `HeldExplosiveMesh`, `ExplosiveSlotSocketName`, `ExplosiveSlotReach`, `FuseBeepTimer`,
   `HeldGrenadeOffset`, `HeldMineOffset` and `IsHoldingExplosive`. The component does not use
   them, and its own members with the same names do not clash. Step B changes
   `IsHoldingExplosive`, and Step E deletes the rest.
3. **Do not create `/Game/Mods/VRBody/_BP_ExplosivesHandlerComponent` yourself.** The generator
   keeps an existing asset unless it runs with `-Overwrite`.
4. **Commit the editor project's current state** (or at least note what is uncommitted). The
   generated asset is then one clean change in that repository.
5. **Close the editor** and tell Claude. The generator runs as a commandlet and needs the editor
   closed.

## What the component uses

All of these exist now. "Public" means no Private flag on the variable and the Public access
specifier on the function.

**`_BP_VRBody`**

| Member | Kind | Type or signature | Status |
|---|---|---|---|
| `VRBodyMesh` | component | Skeletal Mesh Component | exists |
| `HackerPawn` | variable | `PAWN_Hacker_Simple` object reference | exists, public |
| `SlotExplosive` | variable | `ITEM_HandheldExplosive_Base` object reference | exists, public |
| `SlotExplosiveIndex` | variable | Integer | exists, public |
| `IsExplosiveSlotShown` | function, pure | output `Result` (Boolean) | exists, public |
| `UpdateExplosiveSlot` | function | no inputs, no outputs | exists, public |

**`_BP_HandInteractionComponent`**

| Member | Kind | Type or signature | Status |
|---|---|---|---|
| `HeldItemCategory` | variable | `_ENUM_ItemCategory` | exists, public |
| `IsChannelingWeaponSource` | variable | Boolean | exists, public |
| `IsSnappedToInteractionSource` | variable | Boolean | exists, public |
| `bIsMainHand` | variable | Boolean | exists, public |
| `IsReachingSocket` | function | inputs `InTogglerName` (Name), `InRange` (Float); output `ReturnValue` (Boolean) | exists, public |
| `SetHeldItemCategory` | function | input `ItemCategory` (`_ENUM_ItemCategory`) | exists, public |

**Game dummies and mod assets**

| Member | Kind | Status |
|---|---|---|
| `PAWN_Hacker_Implant.ReceiveInputForHotbarSlotByIndex(SlotNumber, Activate)` | custom event | exists |
| `ITEM_HandheldExplosive_Base`, `WEAPON_ProximityMineManager` | classes, for the casts | exist |
| `ITEM_WeaponBase.DisplayMesh`, `ITEM_WeaponBase.AnimBP` | variables | exist, types match the game |
| `ITEM_HandheldConsumable_Base.GetTotalConsumableItemCount` | function, pure | exists |
| `_BI_VRWeapon.SetSourceMesh(SourceMesh)`, `_BI_VRWeapon.UseSourceMesh(Value)` | interface functions | exist |
| `_ENUM_ItemCategory`: `None`, `HandheldGrenade`, `HandheldProximityMine` | enum entries | exist |
| `Weapon_Grenade_Shared_Initiate_Striker_Cue`, `Player_Foley_Grenade_Initiate_Cue`, `Player_Foley_Pipe_ReadySwing_Cue`, `Weapon_Grenade_Shared_CountDown_Cue` | Sound Cue dummies | exist |

## After the generation

- Steps B to D reference the component by its class, its variables and its functions. Its
  members are exactly as Step A lists them.
- If the component needs a change later, tell Claude: the change goes into the generator. A run
  with `-Overwrite` replaces the asset, so changes made by hand in the editor would be lost.
- After a run with `-Overwrite`, open the editor and compile `_BP_HandInteractionComponent`,
  `_BP_VRBody` and the anim BP. They find the component's members by name.
