# PR draft: Quick consumables on the VR body

> **Status: draft.** The Blueprint part (`quick-consumables-blueprints.md`) and the plugin part
> are built. Not yet tested in the game; the slots' `WristTransform` and
> `InteractionSourceTransform` are not tuned yet (step 9 of the plan). When the work is merged,
> the parts that still hold move into a document under `documentation/` and this file is
> deleted.

- **Branch:** `feature/quick-consumables`
- **Title:** `feat(vr): use a medipatch or a battery pack from the VR body`

## Summary

Using a medipatch or a battery pack takes too long in VR. The player picks it in the item
selector, which holsters the weapon, does the use gesture, and then draws the weapon again.

This PR puts a medipatch on the right upper arm and a battery on the left chest of the VR
body, above the access card. Each one shows only while the inventory has one. To use one:

1. Move the left hand to it and press the grip. The hand snaps to it, with its own hand pose.
2. Keep the grip held for 1 s. One item is used, and one quick pulse confirms it. For the next
   one, release the grip and hold it again.

The right hand keeps its weapon the whole time, and nothing is equipped. The use is refused at
full health or energy. A new option, Preferred Battery, picks the battery kind when the player
carries both regular and ICad batteries.

## The problem

In the flat-screen game a hotbar key uses a medipatch or a battery pack. In VR the player:

1. opens the item selector and picks the item, which holsters the weapon in the right hand;
2. does the use gesture, while the game plays its use animation;
3. draws the weapon again.

In a fight this takes several seconds, and the weapon is gone for all of them.

## How the game uses these items

The hotbar calls `ActivateHotbarSlot` on the item, which calls `ITEM_ConsumableBase.Activate`:

1. `TryUseHandheldItem` finds the handheld manager of the item (`HANDHELD_MedipatchManager`,
   `HANDHELD_BatteryPackManager`) and calls its `Activate`.
2. `ITEM_HandheldDevice_Base.Activate` equips the manager and queues its use montage on
   `COMP_ActionManager`.
3. A notify in the montage sends the item's `ConsumeMessage`. `ConsumeDevice` then calls
   `UseConsumable(Character)` on the active stack and holsters.

`UseConsumable` is the use itself, and it needs nothing to be equipped:

| Class | What its `UseConsumable` does |
|---|---|
| `PATCH_Medipatch` | Applies `MedipatchModApplyData` and `HealReductionModApplyData` to `COMP_AttribManager`, then calls the parent. |
| `ITEM_BatteryPack` | Applies `BatteryApplyData` to `COMP_AttribManager`, then calls the parent. |
| `ITEM_DermalPatch_Base` | Counts the patch achievement, then calls the parent. |
| `ITEM_ConsumableBase` | Plays the item's `ConsumableSound` and removes one item from its bag (`RemoveItemCount`). |

`ConsumableSound` is empty for the patches and the batteries. In the game the sounds come from
the use montages, through anim notifies. Around the `consume` message the patch montage plays
`Interactable_Item_Dermal_Patch_Use_Cue` and `Interactable_Item_Dermal_Patch_Apply_Cue`, and
the battery montage plays `Interactable_Item_BatteryPack_Blue_Use_Cue`. The ICad battery uses
the battery montage.

The battery montage also spawns the Niagara effect `NS_BatteryHackerFX` at that moment,
attached to the arms mesh: arcs between the right hand's finger bones (`RightHandIndex2` ...
`RightHandThumb3`) and a flare. The patch montage spawns no effect.

The quick use calls only `UseConsumable`, so the player gets the effect, and the game's use
animation does not play. The source then plays the same cues itself (`UseSounds`). The plugin
spawns `NS_BatteryHackerFX` on the VR body's mesh, with the bones of its own copy moved to the
hand that used the battery. A Blueprint cannot change a Niagara data interface's bones. The
game's left-hand arcs, `NS_PowerStationHackerFX`, are not used: they also play a welding sound
and have no flare.

`ITEM_ICadBattery` is a child class of `ITEM_BatteryPack` that restores energy to the maximum.
The battery slot looks up each kind by its exact class, in the order the Preferred Battery
option sets, so it never mixes the two kinds up.

## Design

### Step 1: snapping (Blueprint, existing system)

The VR body already has snappable interaction sources: the handguards of two-handed weapons and
the power stations. The hand interaction does the rest:

- `_BP_VRBody.GetNearestInteractionSource` searches `InteractionSources` for the nearest
  enabled source (`IsEnabled`) within its `OuterInteractionDistance`.
- Near a source, the hand blends towards its `InteractionPose` (`HandleInteractionSources`).
- The grip calls `TryGrab`, which calls the source's `TrySnap`. The hand then sits at the
  source's `WristCollisionSphere` with `InteractionPoseWeight` 1.
- Opening the grip calls `TryRelease`, which unsnaps.

So step 1 needs only new sources on the VR body. No new hand logic and no plugin code.

Every source has a type (`_ENUM_InteractionSourceType`). When the weapon changes, the VR body
destroys only the weapon types (`DestroyInteractionSourcesOfTypes` with `GunOffhandGrip` and
`MeleeOffhandGrip`), so the quick consumable sources stay. They are added with
`AddInteractionSource` and have the types `QuickMedipatch` and `QuickBattery`.

### Step 2: the 1 s grip hold (plugin)

The proposal was to call the source's `TryInteract` after the 1 s hold. **That does not work as
the use:** `_BP_HandInteractionComponent.HandleInteractionSources` already calls
`ActiveInteractionSource.TryInteract` every tick, while the hand is near a source and
while it is snapped. Each source decides by itself whether that call does anything (the power
station checks `InteractionPoseWeight` and its cooldown). A source cannot tell that
call apart from one the plugin makes.

So the plugin decides when, and the source does the use: `TryUse` on the source calls the
item's own `UseConsumable` (see "How the game uses these items"). The quick consumable sources
keep the base class's `TryInteract`, which does nothing.

With every controller input, for each hand, the plugin:

1. checks that the hand is snapped (`IsSnappedToInteractionSource`) to a
   `_BP_QuickConsumableSourceComponent` (`ActiveInteractionSource`). The source's `Type` gives
   the kind: `QuickMedipatch` restores health, `QuickBattery` energy;
2. starts a timer while the grip that snapped the hand stays held;
3. after 1 s, refuses the use when the attribute the item restores is at 97 % of its maximum or
   more, or when the source's `CanUse` is false (no stack left, or the game has disabled the
   equipment, for example during a heroic action). A refused hold gives two weak pulses. No
   message is shown;
4. otherwise calls the source's `TryUse`, with one quick pulse;
5. waits for the grip to be released. The next use needs the grip held again for 1 s.

Releasing the grip before 1 s uses nothing; the hand lets go as usual. The release of a grip
that held a quick consumable is not a grip gesture: it does not toggle the vision unit near the
shoulders. A press that snaps the left hand to a quick consumable does not toggle the energy
shield either. `UseConsumable` removes one item from its bag,
the bag broadcasts the change, and the VR body updates its slots; after the last item the slot
hides and the hand lets go. A game state change drops both holds and calls
`SetQuickConsumablesEnabled`, so the slots show only in play.

The full check is in the plugin because the attributes are native classes of the game that no
mod Blueprint can read. It ignores the medipatch's healing over time, so a second patch can be
used while the first one heals, as in the game.

### Blueprint part

See `quick-consumables-blueprints.md`: the source class `_BP_QuickConsumableSourceComponent`
(made by the AssetGen generator `QuickConsumableSource`), the allowed hands of every interaction
source, the VR body slots, the skeleton sockets, the hand poses, and the order of the work.

### Plugin part

The PR starts with three refactor commits. The quick consumables build on them:

| Commit | Change |
|---|---|
| `refactor(vr): move ThrowContext into vr_game_context.hpp as GameContext` | The struct with the world, the pawn and the VR body that the plugin passes to its VR modules is `GameContext` in its own header, `SystemShockVR\vr_game_context.hpp`. It uses only forward declarations, so any module can include it without the throw code. `UEVRPlugin::game_context()` fills it. |
| `refactor(vr): add get_hand_interaction next to GameContext` | `get_hand_interaction(context, hand)` in `vr_game_context.{hpp,cpp}` returns the VR body's hand interaction of a hand, or nullptr when the VR body is not valid. `VRThrowable::held` and the quick consumables use it. |
| `refactor(vrbody): name interaction sources by type, not by weapon` | The plugin, the BridgeSDK and the AssetGen explosives handler follow the Blueprint refactor in `interaction-source-types.md`: one `InteractionSources` array, source types, generic names. `IsTwoHandingWeapon` is `IsTwoHandingMeleeWeapon`, and a lever no longer counts as a two-handed melee grip. |

The quick consumables themselves:

| File | Change |
|---|---|
| `SystemShockVR\vr_quick_consumables.{hpp,cpp}` | New. `VRQuickConsumables::handle_grip(GameContext, VRHand, grip_down)` (steps 1 to 5 above), `is_snapped` and `set_in_play`. A table of the two kinds: name, source type, attribute. `kHoldSeconds` 1, `kFullFraction` 0.97. |
| `SystemShockVR\vr_quick_consumable_effect.{hpp,cpp}` | New. `VRQuickConsumableEffect::play(context, hand, system_path)`: spawns the kind's use effect inactive on `VRBodyMesh`, renames the `RightHand*` bones of its skeletal mesh data interface to the hand that used the item, then activates it. The kind table holds the path; the medipatch has none. |
| `SystemShockVR\vr_attributes.{hpp,cpp}` | New. `VRAttributes::ratio(pawn, VRAttribute)`: health or energy over its maximum, read from `COMP_AttribManager` as the HUD does. The wrist vitals use it too. |
| `SystemShockVR\plugin.cpp` | `handle_citadel_station_xinput` calls `handle_grip` with `game_context()` for both hands before the throws. The left hand's result keeps the grip release from toggling the vision unit, and `is_snapped` keeps the grip press from toggling the energy shield. `handle_game_state_change` calls `set_in_play`. |
| `SystemShockVR\vr_settings.{hpp,cpp}`, `vr_options_sync.cpp`, `vr_body.cpp` | The Preferred Battery option: `VRSettings::preferred_battery()` (`[general] preferred_battery`, 0 Regular, 1 ICad), the row's binding, and `SetPreferICadBattery` in `VRBody::apply_custom_vr_game_options`. |
| `SystemShockVR\BridgeSDK\` | Regenerated for the new class, the VR body members and `AllowedHands`. |
| `SystemShockVR\SystemShockVR.vcxproj`, `.filters` | The new files. |

Log lines (warn level, see `plugin-logging.md`):

- `[vr_quick_consumables][use] Left hand used a medipatch`
- `[vr_quick_consumables][can_use] No medipatch: health is full (98 %)`
- `[vr_quick_consumables][can_use] No battery: none left or equipment disabled`
- `[vr_body][apply_custom_vr_game_options] Preferred battery ICad applied`

## Open questions

The plan in `quick-consumables-blueprints.md` answers the questions about the place of the use,
the allowed hands, play state, and full health or energy. Left:

1. **Progress while holding.** Only two haptic pulses show the hold now. A hand animation that
   presses the patch or the battery during the second would show it better.
2. **Settings.** The 1 s hold is a constant (`VRQuickConsumables::kHoldSeconds`). An
   `[quick_consumables]` section with `enabled` and `hold_seconds` would follow the
   `[explosives]` settings.
3. **Gesture conflicts.** The left grip release near the shoulders toggles the vision unit, and
   the left grip near the right inner wrist toggles the energy shield. The battery slot on the
   left chest and the medipatch slot on the right upper arm must stay out of those zones.

## Test plan

- **Visibility:** load a save with no medipatches and no battery packs: no slot shows. Pick one
  up: its slot shows. Use the last one: it hides.
- **Snap:** move the left hand to each slot. The hand blends into the new pose and snaps on the
  grip. Opening the grip lets go.
- **Use:** snap with the grip and keep it held 1 s: one quick pulse, the log shows the use, the
  stack count drops by one, health or energy rises, and the game's use sounds play at the slot.
  Release before 1 s: nothing is used. Keep holding after a use: no second use until the grip is
  released and held again.
- **Weapon kept:** with a pistol in the right hand, use a medipatch with the left hand. The
  pistol stays drawn and fires right after.
- **No gestures:** a quick use with the slot near the shoulders does not toggle the vision unit
  when the grip opens.
- **Full:** at full health, or at 98 %, the 1 s medipatch hold gives two weak pulses and uses
  nothing. The same for the battery at full energy.
- **Last item:** use the last one. The hand lets go and the slot hides.
- **Preferred battery:** with both kinds and Preferred Battery Regular, the slot shows and uses
  regular batteries; with ICad, ICad batteries. With only one kind, that kind.
- **Automatic test:** a feature test `tests\features\quick-consumables\` with the simulator:
  grant items (`COMP_Inventory_C.GrantItem`), snap the left hand with `hand_moves.py`, hold the
  grip, and check the stack count and `COMP_AttribManager` health.
