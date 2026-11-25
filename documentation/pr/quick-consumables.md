# PR draft: Quick consumables on the VR body

> **Status: draft.** The plugin prototype described here is written and builds. The Blueprint
> part is planned in `quick-consumables-blueprints.md`; that plan also changes the plugin part
> (the use, the full check, the Preferred Battery option). Without the Blueprint part the plugin
> code does nothing: no interaction source carries the tags it looks for. When the work is
> merged, the parts that still hold move into a document under `documentation/` and this file is
> deleted.

- **Branch:** `feature/quick-consumables`
- **Title:** `feat(vr): use a medipatch or a battery pack from the VR body`

## Summary

Using a medipatch or a battery pack takes too long in VR. The player picks it in the item
selector, which holsters the weapon, does the use gesture, and then draws the weapon again.

This PR puts a medipatch on the right upper arm and a battery pack on the left chest of the VR
body, above the access card. Each one shows only while the inventory has one. To use one:

1. Move the hand to it and hold the grip. The hand snaps to it, with its own hand pose.
2. Hold the trigger of that hand for 1 s. One item is used.

The other hand keeps its weapon the whole time, and nothing is equipped.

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
| `ITEM_ConsumableBase` | Plays the item's sound and removes one item from its bag (`RemoveItemCount`). |

The quick use calls only `UseConsumable`. The player hears the item's sound and gets its
effect. The game's use animation does not play.

`ITEM_ICadBattery` is a child class of `ITEM_BatteryPack`. It is not a battery pack for the
player, so the quick battery matches the exact class `ITEM_BatteryPack_C`.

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

### Step 2: the 1 s trigger hold (plugin)

The proposal was to call the source's `TryInteract` after the 1 s hold. **That does not work as
a trigger:** `_BP_HandInteractionComponent.HandleInteractionSources` already calls
`ActiveInteractionSource.TryInteract` every tick, while the hand is near a source and
while it is snapped. Each source decides by itself whether that call does anything (the power
station checks the hand, `InteractionPoseWeight` and its cooldown). A source cannot tell that
call apart from one the plugin makes.

So the plugin does the use itself with the game's `UseConsumable` (see "How the game uses these
items"). The quick consumable sources keep the base class's `TryInteract`, which does nothing.
"Open questions" lists the Blueprint alternative.

With every controller input, for each hand, the plugin:

1. checks that the hand is snapped (`IsSnappedToInteractionSource`) to a source with the tag
   `QuickMedipatch` or `QuickBattery` (`ActiveInteractionSource`);
2. takes that hand's trigger away from the game, from the aimed throw and from the expanded
   minimap;
3. starts a timer on the trigger press, with a short weak haptic pulse;
4. after 1 s of holding, finds the first stack of the item in the inventory, skipping the
   overflow bag, and calls its most derived `UseConsumable` through `VirtualCall`. Then a
   stronger pulse. Another use needs a new trigger press;
5. when that was the last item, calls the hand's `TryRelease`, so the hand lets go.

Releasing the trigger before 1 s uses nothing. When the game has disabled the equipment
(`COMP_HackerInventory.IsEquipmentDisabled`, for example during a heroic action), the use is
refused; the game checks the same before its own use montage. A game state change drops both
holds.

### Blueprint part (planned)

See `quick-consumables-blueprints.md`: the new source class
`_BP_QuickConsumableSourceComponent`, the allowed hand of every interaction source, the VR body
slots, the skeleton sockets, the hand poses, and the order of the work.

### Plugin part (done)

The PR starts with three refactor commits. The quick consumables build on them:

| Commit | Change |
|---|---|
| `refactor(vr): move ThrowContext into vr_game_context.hpp as GameContext` | The struct with the world, the pawn and the VR body that the plugin passes to its VR modules is `GameContext` in its own header, `SystemShockVR\vr_game_context.hpp`. It uses only forward declarations, so any module can include it without the throw code. `UEVRPlugin::game_context()` fills it. |
| `refactor(vr): add get_hand_interaction next to GameContext` | `get_hand_interaction(context, hand)` in `vr_game_context.{hpp,cpp}` returns the VR body's hand interaction of a hand, or nullptr when the VR body is not valid. `VRThrowable::held` and the quick consumables use it. |
| `refactor(vrbody): name interaction sources by type, not by weapon` | The plugin, the BridgeSDK and the AssetGen explosives handler follow the Blueprint refactor in `interaction-source-types.md`: one `InteractionSources` array, source types, generic names. `IsTwoHandingWeapon` is `IsTwoHandingMeleeWeapon`, and a lever no longer counts as a two-handed melee grip. |

The quick consumables themselves:

| File | Change |
|---|---|
| `SystemShockVR\vr_quick_consumables.{hpp,cpp}` | New. `VRQuickConsumables::handle_trigger(GameContext, VRHand, trigger_down)` (steps 1 to 5 above), `reset`. A table of the two kinds: name, source tag, item class. |
| `SystemShockVR\plugin.cpp` | `handle_citadel_station_xinput` calls `handle_trigger` with `game_context()` for both hands before the throws. A hand that is snapped to a quick consumable mutes its trigger, skips the aimed throw and, for the left hand, the expanded minimap. `handle_game_state_change` calls `reset`. |
| `SystemShockVR\SystemShockVR.vcxproj`, `.filters` | The new files. |

The plugin depends only on members that exist in the BridgeSDK today
(`IsSnappedToInteractionSource`, `ActiveInteractionSource`, `TryRelease`) and on the
native `ComponentHasTag`. It needs no regenerated headers. Every function stays under 50 lines.

Log lines (warn level, see `plugin-logging.md`):

- `[vr_quick_consumables][use] Left hand used a medipatch (stack 3 -> 2)`
- `[vr_quick_consumables][use] No battery pack left for the Left hand`
- `[vr_quick_consumables][use_stack] Equipment is disabled, no use`
- `[vr_quick_consumables][let_go_when_empty] Last medipatch used, Left hand lets go`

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
- **Use:** snapped, hold the trigger 1 s: the log shows the use, the stack count drops by one,
  health or energy rises, and the item's sound plays. Release before 1 s: nothing is used.
  Keep holding after a use: no second use until the trigger is pressed again.
- **Weapon kept:** with a pistol in the right hand, use a medipatch with the left hand. The
  pistol stays drawn and fires right after.
- **Trigger kept from the game:** snapped with the right hand, the trigger fires nothing. Snapped
  with the left hand, the expanded minimap does not show and no aimed throw starts.
- **Last item:** use the last one. The hand lets go and the slot hides.
- **ICad battery:** with only the ICad battery in the inventory, the battery slot stays hidden.
- **Automatic test:** a feature test `tests\features\quick-consumables\` with the simulator:
  grant items (`COMP_Inventory_C.GrantItem`), snap the left hand with `hand_moves.py`, hold the
  trigger, and check the stack count and `COMP_AttribManager` health.
