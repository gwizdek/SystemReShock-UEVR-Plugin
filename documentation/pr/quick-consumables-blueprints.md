# Plan: Quick consumables, Blueprint part

> **Status: plan, not started.** This is the Blueprint part of `quick-consumables.md`. The steps
> under "In the editor" are done by hand in the Unreal editor; "In the repository" follows
> after. When the work is merged, this file is deleted.

- **Branch:** `feature/quick-consumables`, after the interaction source refactor (`6e9b444`)

## Summary

A medipatch shows on the right upper arm and a battery on the left chest of the VR body, each
only while the inventory has one. Each one is an interaction source, so an empty hand snaps to
it with the grip. The plugin times the 1 s grip hold and then asks the source to use one item.

- **The source does the use.** A new child class of `_BP_InteractionSourceComponent`,
  `_BP_QuickConsumableSourceComponent`, knows its item classes. It finds the stack, shows or
  hides its slot with the item's own mesh, uses one item, and lets the hand go when none is
  left. The VR body only places two of them and tells them when the inventory changes.
- **The class is generated.** A new AssetGen generator, `QuickConsumableSource`, writes it and
  the dummy game classes it needs, like the `ExplosivesHandler` generator writes
  `_BP_ExplosivesHandlerComponent`. The other Blueprint changes are made by hand.
- **Full health or energy is checked by the plugin.** At 97 % or more of the maximum the use is
  refused. A mod Blueprint cannot read the attributes (see "The items").
- **Allowed hands.** Every interaction source gets `AllowedHands`, an array of `_ENUM_VRHand`.
  Both quick slots take the left hand only, so the right hand keeps the weapon.
- **Preferred battery.** A new VR option, Preferred Battery (Regular or ICad), says which battery
  the slot offers when the player has both. With only one kind, the slot offers that one.

Why the source does the use, not the plugin:

- The slot needs the stack lookup anyway, to show or hide itself. The use then shares it.
- A Blueprint call to `UseConsumable` runs the item's own override (`PATCH_Medipatch`,
  `ITEM_BatteryPack`, `ITEM_ICadBattery`) by itself. The plugin needs `VirtualCall` for that.
- Every way the last item goes away lets the hand go, not only the quick use: also a drop in
  the MFD, or the game's own use from the item selector.
- A third quick consumable needs one more component and no new code.
- The power station and the lever already work this way: a child class of the source with its
  own logic.

## What the current Blueprints give

Checked in the cooked bytecode of 2026-11-24 and in the game's assets.

**Interaction sources.**

- `_BP_InteractionSourceComponent.InitGripSource` adds the two collision spheres
  (`SourceCollisionSphere` at `InteractionSourceTransform`, `WristCollisionSphere` at
  `WristTransform`) to the owner and attaches them to the source. A weapon source gets it
  through `InitInteractionSource`, which copies the fields of a `_BP_InteractionSource` object
  from the weapon's anim BP. A source placed in the component tree must call it itself.
- The defaults: `OuterInteractionDistance` 8, `InnerInteractionDistance` 5,
  `InteractionSourceTransform` rotated -90 around X. `TargetMesh` is not read anywhere.
- `TrySnap` refuses while `IsSnapping` is true. It stores the hand in `HandInteractionRef` and
  sets `IsSnapping`. The source's `TryRelease` clears both.
- `_BP_VRBody.GetNearestInteractionSource(MotionController)` skips a source with `IsEnabled`
  false. So a disabled source is out of reach, but a hand that is already snapped stays snapped.
  Its only caller is `_BP_HandInteractionComponent.HandleInteractionSources`.
- `CreateWeaponInteractionSourceComponents` and `HolsterWeapon` destroy only the types
  `GunOffhandGrip` and `MeleeOffhandGrip`. The quick sources stay.
- `_BP_PowerStationInteractionSourceComponent.TryInteract` acts only for the left hand
  (`HandInteraction.Hand == Left`).

**The hand.**

- **Only an empty hand reaches a source.** `HandleInteractionSources` looks for no source while
  the hand holds a weapon, a grabbed item or an explosive, or points with the index finger. A
  handheld consumable of the game (the battery or medipatch from the item selector) counts as a
  weapon: `IsHoldingWeapon` is true and `IsHoldingHandheldConsumable` too. `TryGrab` also does
  not snap while the hand holds a weapon or an explosive. So the rule "the hand can only hold a
  quick consumable if it is empty" needs no new check.
- **A gap in that branch.** When the hand gets busy while it is snapped, the branch clears
  `ActiveInteractionSource` and `IsSnappedToInteractionSource`, but does not call the source's
  `TryRelease`. The source keeps `IsSnapping` true, and its `TrySnap` refuses every hand from
  then on. A weapon source is destroyed on the next weapon change, so this did not show before.
  A quick source lives as long as the VR body. Example: the left hand holds the medipatch, the
  player picks a battery in the item selector, and the game puts the battery in the left hand.
  The medipatch source can then never be snapped again.
- A snapped hand keeps `HeldItemCategory` None. `TryRelease` on the hand calls the source's
  `TryRelease` and clears `ActiveInteractionSource`.
- The anim BP reads `InteractionPose` and `InteractionPoseWeight` of each hand and blends to
  the pose's hand animation (`CHA_Hand_<Pose>_Left` / `_Right` in
  `/Game/Mods/VRBody/HandAnimations`).

**The inventory.**

- Every bag change is broadcast twice: on the bag (`InventoryBag.OnBagChanged(SlotIndex)`) and
  on the inventory (`COMP_Inventory.OnBagChanged(Bag, SlotIndex)`). So the VR body binds once,
  on `COMP_HackerInventory`, not on each bag.
- `InventoryBag.FindItem(ItemClass, RequireUnslottable, AnyDerivedClass)` with
  `AnyDerivedClass` false matches the exact class. So `ITEM_ICadBattery`, a child of
  `ITEM_BatteryPack`, is not found as a battery pack, and the other way round.
- `InventoryBag.IsOverflowBag` tells the overflow bag. The game's handheld consumables do not
  count items there.
- The game's own count (`ITEM_HandheldConsumable_Base.TotalConsumableCount` in
  `HANDHELD_MedipatchManager`) is not usable here: the manager is created on the first use
  (`ITEM_ConsumableBase.GetOrCreateHandheldItem`), so before that there is none to ask.

**The items.**

| Item class | What `UseConsumable` restores | Full when | Mesh and material |
|---|---|---|---|
| `PATCH_Medipatch_C` | `ATTRIB_Health`, over time | `ATTRIB_Health` >= `ATTRIB_HealthMax` | `DermalPatch_Rig`, `MatInst_DermalPatch_FirstPerson_Medi` |
| `ITEM_BatteryPack_C` | `ATTRIB_Energy`, a part of it | `ATTRIB_Energy` >= `ATTRIB_MaxEnergy` | `SkelMesh_BatteryPacks`, `MatInst_BatteryPack` |
| `ITEM_ICadBattery_C` | `ATTRIB_Energy`, to the maximum | the same | `SkelMesh_BatteryPacks` (inherited), `Material_iCadBattery` |

The attributes are `AttributeDef` assets in `/Game/Blueprints/Attributes/`, read through
`UAttribManagerComponent`. Both are native classes of the game's own C++ module. The Unreal
project is Blueprint only and has neither, and a dummy Blueprint cannot stand in for a native
class. So no mod Blueprint reads an attribute. The plugin does: `ratio_of` in
`vr_wrist_vitals.cpp` divides an attribute's value by its maximum, as the HUD does. The game
itself uses an item at full health or energy too.

`ITEM_ConsumableBase.GetDisplayMesh` loads the item's `DisplayMesh` and caches it.
`DisplayMeshMaterial` is a plain reference.

**Dummy game classes in the Unreal project.** A mod Blueprint can use a game class only through
a dummy: a Blueprint at the game's path with the members the mod uses, under the same names and
with the same parameters. Dummies are in chunk 0 and never ship; in the game the real class is
loaded instead. The dummies the new class needs:

| Dummy | Path under `/Game/Blueprints/` | Today |
|---|---|---|
| `COMP_Inventory` | `Inventory/COMP_Inventory` | Exists, made by hand, no members. Parent of the `COMP_HackerInventory` dummy. |
| `ITEM_Base` | `Inventory/ITEM_Base` | Exists, variable `ItemType`. |
| `PAWN_SystemShockCharacter`, `PAWN_Hacker_Simple` | `Characters/...` | Exist; `PAWN_Hacker_Simple` has `COMP_HackerInventory`. |
| `InventoryBag` | `Inventory/InventoryBag` | Missing. |
| `ITEM_ConsumableBase` | `Inventory/Items/ITEM_ConsumableBase` | Missing. |
| `ITEM_DermalPatch_Base`, `PATCH_Medipatch` | `Inventory/Items/Patches/` | Missing. Needed only to pick the classes in the VR body's components. |
| `ITEM_BatteryPack`, `ITEM_ICadBattery` | `Inventory/Items/Batteries/` | Missing. The same. |

**The VR body today.** BeginPlay binds the weapon events of `HackerPawn.COMP_HackerInventory`
and stores it in `BoundHackerInventory`; EndPlay unbinds them. The explosive slot is switched
off outside play by `SetExplosiveSlotEnabled`, which the plugin calls on every game state
change.

## Target

### `_BP_InteractionSourceComponent`

| Member | What it is |
|---|---|
| `AllowedHands: array of _ENUM_VRHand` | Variable, instance editable, default [`Left`, `Right`]. The hands that may use this source. An empty array lets no hand use it. |
| `IsHandAllowed(Hand: _ENUM_VRHand) -> Result: bool` | Pure, Const. `Contains(AllowedHands, Hand)`. |
| `TrySnap` | Also refuses when `IsHandAllowed(InHandInteraction.Hand)` is false. A refusal only sets `Result` to false. It does not clear `IsSnapping` or `SnapStartLocation`: they belong to the hand that holds the source. Otherwise a second hand's refused grip would make the source forget the first hand, and the next grip would snap both. |
| `InitInteractionSource` | Also copies `AllowedHands` from the `_BP_InteractionSource` object. |

`_ENUM_VRHand` does not change. A value that means "both hands" in the enum would also show up in
every function that takes one hand (`ProjectileTrace`, `GetProjectileTrace`, ...), where it means
nothing. The array keeps the enum to real hands.

### `_BP_InteractionSource`

A new variable `AllowedHands: array of _ENUM_VRHand`, default [`Left`]. The weapons' anim BPs hold
instances of this class. They keep the class default unless they set their own, so every weapon
source becomes left-hand only without editing the weapons.

### `_BP_VRBody.GetNearestInteractionSource`

The input is `HandInteraction: _BP_HandInteractionComponent`, in place of the motion controller.
The function measures the distance from that component, which sits on the motion controller with
no offset. A source counts only when `IsHandAllowed(HandInteraction.Hand)` and `IsEnabled` are
true, before the distances. So the other hand does not even blend its pose towards the source.
`HandleInteractionSources` passes `self`.

The `TrySnap` check is a second guard for a caller that does not go through
`GetNearestInteractionSource`.

### `_BP_HandInteractionComponent.HandleInteractionSources`

In the branch for a busy hand, before it clears `ActiveInteractionSource`: when
`IsSnappedToInteractionSource` is true and `ActiveInteractionSource` is valid, call
`ActiveInteractionSource.TryRelease()`. This closes the gap described under "The hand".

### Allowed hands of each source

| Source | `AllowedHands` | Where it is set |
|---|---|---|
| Weapon handguard (`GunOffhandGrip`, `MeleeOffhandGrip`) | [`Left`] | The default of `_BP_InteractionSource`, copied by `InitInteractionSource`. |
| Lever | [`Left`, `Right`] | The default of `_BP_InteractionSourceComponent`. |
| Power station | [`Left`] | The class default of `_BP_PowerStationInteractionSourceComponent`. Its own `Hand == Left` check in `TryInteract` then has no use and goes: only the left hand ever gets the source. |
| `MedipatchSource` | [`Left`] | The component in `_BP_VRBody`. |
| `BatterySource` | [`Left`] | The component in `_BP_VRBody`. |

The weapon handguard and the power station are now fixed to the left hand. With `MainHand` set
to `Left`, the right hand could not reach a handguard. The VR body has no left-handed mode
today, so this does not matter yet.

Behaviour changes: the right hand no longer blends its pose towards a power station or a
handguard, which it does now without effect.

### `_ENUM_InteractionSourceType`

No change. `QuickMedipatch` (4) and `QuickBattery` (5) exist.

### `_ENUM_VRHandPose`

Two new entries at the end, so the existing values stay: `MedipatchHold` (18) and
`BatteryHold` (19).

### New class `_BP_QuickConsumableSourceComponent`

`/Game/Mods/VRBody/InteractionSources/_BP_QuickConsumableSourceComponent`, child of
`_BP_InteractionSourceComponent`.

| Variable | Type | Default | What it is |
|---|---|---|---|
| `ItemClasses` | Array of class of `ITEM_ConsumableBase` | empty | The exact item classes this slot offers, the preferred one first. Instance editable. |
| `SlotMesh` | `SkeletalMeshComponent` reference | None | The mesh that shows the item on the body. Set by the VR body. |
| `ShownClass` | Class (of `Object`) | None | The class whose mesh `SlotMesh` shows now. A plain class, because `GetObjectClass` returns one and the graph only compares it. |
| `UseSounds` | Array of `SoundBase` | empty | The cues `TryUse` plays at the slot: the ones the game's use montage plays when it consumes the item, because the items' `ConsumableSound` is empty. Instance editable. |

| Function | What it does |
|---|---|
| `GetInventory(Character: PAWN_SystemShockCharacter) -> Inventory: COMP_Inventory` | Const. Casts `Character` to `PAWN_Hacker_Simple` and returns its `COMP_HackerInventory`, or None when the cast fails. |
| `FindStackOfClass(Inventory: COMP_Inventory, ItemClass: class) -> Stack: ITEM_ConsumableBase` | Const. For each valid bag in `Inventory.Bags` that is not the overflow bag: `FindItem(ItemClass, false, false)`. Returns the first item found, cast to `ITEM_ConsumableBase`, or None. |
| `FindStack(Inventory: COMP_Inventory) -> Stack: ITEM_ConsumableBase` | Const. `FindStackOfClass` for each class in `ItemClasses`, in order; returns the first stack found. So a preferred class wins whenever the player has one, and the next class is used only when there is none. |
| `CanUse(Character: PAWN_SystemShockCharacter) -> Result: bool` | Const. False when `GetInventory` gives None, when `IsEquipmentDisabled`, or when `FindStack` finds nothing. Otherwise true. Full health or energy is the plugin's check. |
| `TryUse(Character: PAWN_SystemShockCharacter) -> Result: bool` | False when not `CanUse`. Otherwise `FindStack(...).UseConsumable(Character)`, then `SpawnSoundAttached` for each of `UseSounds` on `SlotMesh`, and true. |
| `ShowStack(Stack: ITEM_ConsumableBase)` | When the class of `Stack` is not `ShownClass`: `SlotMesh.SetSkeletalMesh(Stack.GetDisplayMesh())`, then `SetCustomPrimitiveDataFloat(5, 1.0)`, then `SetMaterial` with `Stack.DisplayMeshMaterial` on every material slot, as `_BP_VRBody.ShowSlotMesh` does, and store the class in `ShownClass`. |
| `UpdateSlot(Inventory: COMP_Inventory, Enabled: bool)` | `Stack = FindStack(Inventory)`, `Shown = Enabled AND IsValid(Stack)`. When shown, `ShowStack(Stack)`. Sets `IsEnabled` to `Shown` and `SlotMesh` visibility to `Shown`. When not shown, `IsSnapping` is true, `HandInteractionRef` is valid and its `ActiveInteractionSource` is this source: `HandInteractionRef.TryRelease()`. |
| `SetItemClasses(Classes: array, Inventory: COMP_Inventory, Enabled: bool)` | Sets `ItemClasses`, then `UpdateSlot`. The VR body calls it when the preferred battery changes. |

The patch and battery materials read `EmissiveStrength` from the mesh's custom primitive data,
index 5. The game's pawn sets it to 1 on its weapon mesh (`PAWN_Hacker_Simple.SetEmissiveStrength`);
at the default 0 the item's logo, for example the medipatch's red logo, does not glow. So
`ShowStack` sets it on `SlotMesh`.

The generator also makes empty stand-ins of the three use sound cues at the game's paths under
`/Game/Sound/Interactable/Item/`, in chunk 0, so the VR body can pick them. It keeps a stand-in
that exists.

`TryUse` does not call `UpdateSlot`: `UseConsumable` removes one item, the bag broadcasts the
change, and the VR body updates the slots from that.

`TryInteract` stays the base class's, which does nothing. The hand calls it every tick while it
is near or snapped (see "Step 2" in `quick-consumables.md`).

### `_BP_VRBody`

Components, all under `VRBodyMesh`:

| Component | Class | Socket | Settings |
|---|---|---|---|
| `MedipatchSlotMesh` | `SkeletalMeshComponent` | `MedipatchSlotSocket` | Mesh `DermalPatch_Rig` for the editor preview; `ShowStack` sets the mesh and the material in the game. Visible false. No collision. |
| `MedipatchSource` | `_BP_QuickConsumableSourceComponent` | `MedipatchSlotSocket` | `Type` QuickMedipatch, `AllowedHands` [Left], `ItemClasses` [`PATCH_Medipatch_C`], `UseSounds` [`Interactable_Item_Dermal_Patch_Use_Cue`, `Interactable_Item_Dermal_Patch_Apply_Cue`], `IsSnappable` true, `IsEnabled` false, `InteractionPose` see step 10. |
| `BatterySlotMesh` | `SkeletalMeshComponent` | `BatterySlotSocket` | No mesh: the battery mesh is not in the Unreal project. `ShowStack` sets the mesh and the material in the game. Visible false. No collision. |
| `BatterySource` | `_BP_QuickConsumableSourceComponent` | `BatterySlotSocket` | `Type` QuickBattery, `AllowedHands` [Left], `ItemClasses` [`ITEM_BatteryPack_C`, `ITEM_ICadBattery_C`], `UseSounds` [`Interactable_Item_BatteryPack_Blue_Use_Cue`], `IsSnappable` true, `IsEnabled` false, `InteractionPose` see step 10. |

| Variable | Type | Default | What it is |
|---|---|---|---|
| `bQuickConsumablesEnabled` | bool | true | False outside play. Like `bExplosiveSlotEnabled`. |

| Function or event | What it does |
|---|---|
| `InitializeQuickConsumables()` | For each of the two sources: set `SlotMesh`, call `InitGripSource`, call `AddInteractionSource`. Then `UpdateQuickConsumables`. |
| `UpdateQuickConsumables()` | When `BoundHackerInventory` is valid: `MedipatchSource.UpdateSlot(BoundHackerInventory, bQuickConsumablesEnabled)`, the same for `BatterySource`. |
| `SetQuickConsumablesEnabled(bEnabled: bool)` | Sets `bQuickConsumablesEnabled`, then `UpdateQuickConsumables`. Like `SetExplosiveSlotEnabled`. |
| `SetPreferICadBattery(bPreferICad: bool)` | `BatterySource.SetItemClasses` with [`ITEM_ICadBattery_C`, `ITEM_BatteryPack_C`] when true, [`ITEM_BatteryPack_C`, `ITEM_ICadBattery_C`] when false. The plugin calls it from the Preferred Battery option. |
| `CustomEvent_BagChanged(Bag, SlotIndex)` | Calls `UpdateQuickConsumables`. Bound to `COMP_HackerInventory.OnBagChanged`. |
| BeginPlay | Where it binds the weapon events to `HackerPawn.COMP_HackerInventory`: also bind `CustomEvent_BagChanged` to its `OnBagChanged`. After that, call `InitializeQuickConsumables`. |
| EndPlay | Where it unbinds the weapon events from `BoundHackerInventory`: also unbind `CustomEvent_BagChanged`. |

Nothing polls every tick.

### `_CH_Hacker_Rig_Skeleton`

| Socket | Bone | Where |
|---|---|---|
| `MedipatchSlotSocket` | The right upper arm, see the note below | Outside of the right upper arm, where a patch would stick. |
| `BatterySlotSocket` | The chest bone of `HolsterAccessCardSocket` | Left chest, above the access card. |

The anim BP can set a bone's scale to 0, which hides everything on it. This is why the explosive
slot is on `Hips` and not on `RightUpLeg` (see "The body slot" in `explosives.md`). Check that
the upper arm bone is never scaled to 0. If it is, put the socket on the nearest bone that is
not, for example the clavicle or the chest, and move it out to the arm with its offset.

### Hand animations and `_CH_Hacker_Rig_Skeleton_AnimBlueprint`

Three new hand animations in `/Game/Mods/VRBody/HandAnimations`, one for each hand that may hold
each item:

| Animation | Copied from | Pose | Hand |
|---|---|---|---|
| `CHA_Hand_MedipatchHold_Left` | `CHA_Hand_CanGrab_Left` | `MedipatchHold` | Left |
| `CHA_Hand_BatteryHold_Left` | `CHA_Hand_CanGrab_Left` | `BatteryHold` | Left |
| `CHA_Hand_BatteryHold_Right` | `CHA_Hand_CanGrab_Right` | `BatteryHold` | Right |

In the anim BP, add the `MedipatchHold` and `BatteryHold` pins to the blend-by-pose nodes and
connect the animations. The right hand's `MedipatchHold` pin needs nothing: that hand never gets
the pose. `CHA_Hand_BatteryHold_Right` is connected but not used while `BatterySource` allows
only the left hand. Adding `Right` to its `AllowedHands` is then the only change needed to let
the right hand hold the battery.

## Steps

Three rounds. The generator needs the editor closed, and it builds on the parent class, so the
hand-made changes to the parent come first, and the VR body, which uses the new class, comes
last.

### Round 1: in the editor (by hand)

Each step can be cooked and tried in the game on its own.

1. **Allowed hands.** Add `AllowedHands` (default [`Left`, `Right`]), `IsHandAllowed` and the
   `TrySnap` check to `_BP_InteractionSourceComponent`, and the copy in
   `InitInteractionSource`. Add `AllowedHands` (default [`Left`]) to `_BP_InteractionSource`.
   Set `AllowedHands` [`Left`] on `_BP_PowerStationInteractionSourceComponent` and remove its own
   hand check. Make the input of `GetNearestInteractionSource` the hand interaction
   (`HandInteraction`) and pass `self` in `HandleInteractionSources`. In `TrySnap`, let a
   refusal only set `Result` to false.
2. **The release fix.** Add the `TryRelease` call to the busy-hand branch of
   `HandleInteractionSources`. Cook and check that handguards, levers and power stations work as
   before, now with the left hand only where the table says so.
3. **Sockets.** Add `MedipatchSlotSocket` and `BatterySlotSocket` to `_CH_Hacker_Rig_Skeleton`.
   Preview `DermalPatch_Rig` on the medipatch socket in the skeleton editor. The battery mesh is
   not in the project, so the battery socket is placed by eye and tuned in the game (step 9).
4. **Hand animations.** Copy the three hand animations, add the two `_ENUM_VRHandPose` entries
   and the anim BP pins (see "Hand animations and `_CH_Hacker_Rig_Skeleton_AnimBlueprint`").
   Nothing sets the poses yet.

Save everything and close the editor.

### Round 2: generators (Claude, editor closed)

5. **The new class and its dummies.** A new generator `QuickConsumableSource` in
   `tools\AssetGen\Source\AssetGen\Private\QuickConsumableSourceGen\`, built like
   `ExplosivesHandlerGen`:
   - It loads `_BP_InteractionSourceComponent`, `_BP_HandInteractionComponent` and the existing
     dummies (`COMP_Inventory`, `ITEM_Base`, `PAWN_SystemShockCharacter`, `PAWN_Hacker_Simple`,
     `COMP_HackerInventory`).
   - It creates the missing dummies, as MenuGen's `Dummy()` does, and keeps them when they exist:
     `InventoryBag` (parent Object; `FindItem(ItemClass, RequireUnslottable, AnyDerivedClass)
     -> FoundItem`, pure `IsOverflowBag() -> Result`), `ITEM_ConsumableBase` (parent
     `ITEM_Base`; variable `DisplayMeshMaterial`; `UseConsumable(Character) -> ConsumedItem`,
     pure `GetDisplayMesh() -> SkeletalMesh`), and the empty item classes
     `ITEM_DermalPatch_Base`, `PATCH_Medipatch`, `ITEM_BatteryPack`, `ITEM_ICadBattery` with the
     game's parents. Names, parameter names and types follow the SDK headers.
   - It adds what is missing to the hand-made `COMP_Inventory` dummy and never recreates it,
     because `COMP_HackerInventory` is its child: variable `Bags` (array of `InventoryBag`),
     dispatcher `OnBagChanged(Bag, SlotIndex)`, function `IsEquipmentDisabled() -> Result`.
   - It writes `_BP_QuickConsumableSourceComponent` with the variables and functions under "New
     class", its graphs laid out for reading.
   - Run: `tools\AssetGen\GenerateAssets.ps1 -RebuildGen -Only QuickConsumableSource`.
6. **The Preferred Battery row.** The choice row in the Menu generator (see "In the repository",
   step 4) and `GenerateAssets.ps1 -Only Menu -Overwrite`, in the same round.

You then open the editor, check the generated assets, and commit them in the Unreal project.

### Round 3: in the editor (by hand)

7. **The VR body.** Add the four components, `bQuickConsumablesEnabled`,
   `InitializeQuickConsumables`, `UpdateQuickConsumables`, `SetQuickConsumablesEnabled`,
   `SetPreferICadBattery` and `CustomEvent_BagChanged`. Bind and unbind in BeginPlay and
   EndPlay. Set `InteractionPose` to `MedipatchHold` and `BatteryHold`.
8. **Compile, cook, deploy.** In the game, call `ShowCollisionSpheres(true)` on both sources
   (UEVR MCP) to see the spheres.
9. **Tune.** Set `InteractionSourceTransform` (the sphere the hand must reach) and
   `WristTransform` (where the snapped wrist goes) on each source, and the mesh offsets, until
   the snapped hand holds the item. `OuterInteractionDistance` and `InnerInteractionDistance`
   start at the defaults, 8 and 5.
10. **Hand poses.** Edit the three animations from step 4 where the `CanGrab` copies do not fit
    the item. This step can come after the plugin works.

### In the repository

After round 3 is cooked:

1. **BridgeSDK.** Regenerate the headers (`tools\UEVRBridgeGen\Generate.ps1`): the new class, the
   new VR body members, `AllowedHands`, and the new entries of `_ENUM_VRHandPose`. Update the `GetNearestInteractionSource` example in
   `tools\UEVRBridgeGen\README.md` to the new signature.
2. **The plugin's quick use** (`vr_quick_consumables.cpp`):
   - `snapped_kind`: the hand's `ActiveInteractionSource` is a quick source when its class is
     `_BP_QuickConsumableSourceComponent`. Its `Type` picks the kind: `QuickMedipatch` is health,
     `QuickBattery` is energy. The component tags go.
   - **Full check.** The kind table holds the name for the log and the attribute path
     (`ATTRIB_Health`, `ATTRIB_Energy`). The value over the maximum comes from `ratio_of`, which
     moves out of `vr_wrist_vitals.cpp` into a small shared file so both use it. At
     `kFullFraction` 0.97 or more the use is refused: 97 % and more counts as full, so 98 %
     refuses. The ratio ignores the medipatch's effect over time, so a second patch can be used
     while the first one heals, as in the game.
   - After the 1 s grip hold: refused when the attribute is full or `source->CanUse(pawn)` is
     false. Then a short refuse pulse (two weak pulses) and no hold; a new press asks again. No
     message is shown.
   - After the 1 s hold: `source->TryUse(pawn)`, and the use pulse on true.
   - `find_stack`, `use_stack` and `let_go_when_empty` go: the source does all three. `TryUse`
     is the class's own function, so the SDK wrapper is enough and no `VirtualCall` is needed.
3. **Play state.** Call `SetQuickConsumablesEnabled` on every game state change, next to
   `VROffhandExplosive::set_in_play` in `plugin.cpp`.
4. **The Preferred Battery option**, the same way as Vital Bars Style:
   - A choice row in the generator's `ListEntries`
     (`tools\AssetGen\Source\AssetGen\Private\MenuGen\MenuGenModWidgets.cpp`), under General:
     `OPTION_VR_PreferredBattery`, "Preferred Battery", choices `REGULAR` and `ICAD`, key
     `preferred_battery`, default 0. Description: "Which battery the battery slot on your chest
     offers when you carry both kinds. With only one kind, the slot offers that one." Generated
     in round 2.
   - `VRSettings::preferred_battery()` reads `[general] preferred_battery` (0 Regular, 1 ICad,
     clamped). One binding line in `vr_options_sync.cpp` with `s_general`.
   - `VRBody::apply_custom_vr_game_options`, which runs after Apply and after every VR body
     spawn, calls `SetPreferICadBattery(preferred_battery() == 1)`.
   - Add the key to the ini example and the list of read values in `vr-options-menu.md`.
5. **The generator.** Add `QuickConsumableSource` to the `-Only` list of `GenerateAssets.ps1`,
   the `Generators` list in `ModAssetGenCommandlet.cpp`, and the generator table in
   `tools\AssetGen\README.md`.
6. **Docs.** Update `quick-consumables.md`: Step 2, the plugin part, the Blueprint part (pointing
   here), the full check and the preferred battery, and remove the open questions this plan
   answers.

## Test plan

The full test plan is in `quick-consumables.md`. The Blueprint part adds:

- **No regression.** Rifle handguard, pipe two-handing, a lever and a power station work as
  before with the left hand.
- **Allowed hand.** The right hand does not blend its pose towards a power station, a handguard,
  the medipatch slot or the battery slot, and does not snap to them. Both hands snap to a lever.
- **Empty hand only.** A hand that holds a grabbed item, an explosive or a handheld consumable of
  the game does not blend or snap to either slot.
- **Release fix.** Snap the left hand to the medipatch, then pick a battery in the item selector,
  so the game puts it in the left hand. After the battery is used or holstered, the left hand
  snaps to the medipatch again.
- **One hand per source.** Snap the right hand to a lever, then grip it twice with the left
  hand: the left hand does not snap.
- **Full.** At full health, and at 98 % of it, the 1 s medipatch hold gives the refuse pulse and
  uses nothing. The same for the battery at full energy. Below 97 %, the use works.
- **Bag change shows and hides.** With none of either: no slot shows. Pick up a medipatch: the
  arm slot shows. Drop it in the MFD: it hides.
- **Overflow bag.** A medipatch only in the overflow bag: the slot stays hidden.
- **Let go on empty.** Snapped to the medipatch, drop the last one in the MFD: the hand lets go.
- **Preferred battery.** With both kinds and Preferred Battery Regular: the slot shows the
  regular battery and uses it. Switch to ICad and Apply: the slot shows the ICad material at once
  and uses ICad batteries. With only one kind, the slot shows and uses that kind whatever the
  option says. Use the last preferred one: the slot changes to the other kind without letting the
  hand go.
- **Outside play.** Open the MFD or a menu: both slots hide and cannot be reached.
- **Weapon change.** Draw and holster a two-handed weapon: `InteractionSources` keeps both quick
  sources.
- **Gestures.** A left grip release while snapped to the battery does not toggle the vision unit.
  The energy shield gesture (left grip at the right inner wrist) still works and does not snap to
  the medipatch.

## Open questions

None. A refused use shows no message; the refuse pulse is the only feedback.
