# AssetGen

An Unreal Engine 4.27 editor plugin. It runs as a commandlet, `ModAssetGen`, and creates the
mod's generated assets in the Unreal project: the VR options page, replacement HUD materials and
textures, and the VR controller button atlas. They are cooked into the mod's Core pak (chunk 10).
Stand-ins that only exist so those assets can be made are cooked into chunk 0, which is never
shipped.

The C++ headers for the plugin are made by a different editor plugin, `tools/UEVRBridgeGen/`.
The two do not depend on each other.

## Where the plugin lives

The source is kept here, in the UEVR plugin repository. The Unreal project gets a directory
junction to this folder:

```cmd
mklink /J "D:\Unreal Engine\Projects\SystemReShock-UE4-Project\Plugins\AssetGen" "C:\_Dev\mods\SystemReShock-UEVR-Plugin\tools\AssetGen"
```

`assetgen.config.json` in this folder holds the engine folder, the Unreal project and the
editor build target. Change them for another machine.

## Running it

Close the Unreal editor, then run from the repository root:

```powershell
.\tools\AssetGen\GenerateAssets.ps1                            # all, create what is missing
.\tools\AssetGen\GenerateAssets.ps1 -RebuildGen                # after a change under Source\
.\tools\AssetGen\GenerateAssets.ps1 -Only CyberHud -Overwrite  # one, create again
```

An asset whose package exists is kept, unless `-Overwrite` is given. The tint collection dummy
(`AssetGen/AssetGenTint.cpp`) is the one exception: every run compares it with the game's
collection and creates it again only when it differs (`documentation/menu-icons.md`). `-RebuildGen` builds the
editor target first; it builds every plugin of the project, so `UEVRBridgeGen` too. The logs go
to `Intermediate\Generate\`.

## Generators

Each generator has its own source folder under `Source/AssetGen/Private/` and its own folder
under `Resources/` for its PNGs and the scripts that make them:

| Generator | Source folder | Resources folder | Creates | Documentation |
|---|---|---|---|---|
| `Menu` | `MenuGen/` | `Resources/MenuGen/` | The VR options page and its category icon | `documentation/vr-options-menu.md`, `documentation/menu-icons.md` |
| `HudIcon` | `HudIconGen/` | `Resources/HudIcon/` | The HUD email icon | `documentation/hud-materials-in-vr.md` |
| `ButtonAtlas` | `ButtonAtlasGen/` | `Resources/ButtonAtlas/` | The VR controller button atlas | `documentation/menu-icons.md` |
| `CyberHud` | `CyberHudGen/` | `Resources/CyberHud/` | The cyberspace HUD materials and textures | `documentation/hud-materials-in-vr.md` |
| `WorldUi` | `WorldUiGen/` | none | The post-process material that draws up to 12 widget components after DLSS | `documentation/world-ui-panels.md` |
| `WristVitals` | `WristVitalsGen/` | `Resources/WristVitals/` | The health and energy ring flipbooks for the wrist device and their material, which also plays the reader's own flipbook in the inner ring | `Resources/WristVitals/README.md` |
| `ProjectileTrace` | `ProjectileTraceGen/` | none | `M_ProjectileTrace`, the grenade path's ribbon material in the laser's style, coloured by the particle colour, and a chunk-0 stand-in for the game's `VT_VolumetricNoise` that it samples | `documentation/explosives.md` |
| `ArmAnimation` | `ArmAnimationGen/` | `Resources/ArmAnimation/` | `CHA_Hand_GrenadeArm_Left`, the game's grenade arm animation mirrored onto the VR rig's left hand; `CHA_Hand_ProxMineHold_Right` and `_Left`, the game's grip on the proximity mine for both hands; it logs the left mirror of the explosives' right offsets | `Resources/ArmAnimation/README.md` |
| `ExplosivesHandler` | `ExplosivesHandlerGen/` | none | `_BP_ExplosivesHandlerComponent`, the Blueprint component that takes an explosive from the VR body's slot, holds and arms it in the offhand and lets go of it; its variables, functions and graphs, laid out for reading | `documentation/explosives.md` |
| `SlotPlaceholder` | `SlotPlaceholderGen/` | none | `MI_ExplosiveSlotPlaceholder`, the dim blue glow that the explosive slot shows while the left hand holds an explosive: an instance of the game's `M_Pickup_Restoratives_Depth`, with a chunk-0 stand-in for that material | `documentation/explosives.md` |
| `QuickConsumableSource` | `QuickConsumableSourceGen/` | none | `_BP_QuickConsumableSourceComponent`, the interaction source of a quick consumable slot on the VR body: it finds the stack in the inventory, shows its mesh, lets the hand go when the stack is gone and uses one item; its variables, functions and graphs, laid out for reading. First it makes the chunk-0 dummies of the game's inventory classes it needs (`InventoryBag`, `ITEM_ConsumableBase` and four item classes) and adds three members to the hand-made `COMP_Inventory` dummy. It keeps existing dummies, also with `-Overwrite`, and only adds missing members | `documentation/pr/quick-consumables-blueprints.md` |
| `HeadlampDummies` | `HeadlampDummiesGen/` | none | The chunk-0 dummies the VR body's headlamp needs: `HARDWARE_VisionUnit_Base`, its parents `ITEM_UpgradeBase` and `ITEM_HardwareBase`, and its child `HARDWARE_HeadLamp` (empty), `FindItem` on the hand-made `COMP_Inventory` dummy, and `SM_HeadLantern`, a stand-in for the pickup's mesh made from the engine's cylinder at 10 cm. It keeps existing dummies, also with `-Overwrite`, and only adds missing members; `-Overwrite` makes the mesh stand-in again | `documentation/pr/headlamp.md` |

`AssetGen/` holds the commandlet and what the generators share: the asset and material helpers,
the helper for dummies of the game's Blueprint classes (`AssetGenDummy`), and the dummy of the
game's tint collection, which is made before any generator runs.

A new generator gets its own folder with a `Generate(const FAssetGenContext&)` function, one
line in `Generators` in `AssetGen/ModAssetGenCommandlet.cpp`, and its name in the `-Only` list
of `GenerateAssets.ps1`. The module is a unity build, so every file-local name must be unique
across the whole module.

## Files made from the game's own data

PNGs that hold pixels of the game's own textures are not in git, because the game's art is not
ours to share. `.gitignore` lists them. Make them again before running `GenerateAssets.ps1` on a
new machine. Each script reads the cooked textures from the asset dump in `dumps\` at the
repository root, which must exist first:

| PNG | Made by |
|---|---|
| `Resources/CyberHud/T_ConnectionIntegrity*.png`, `T_ConnectionStatus*.png` | `Resources/CyberHud/export-cooked-texture.ps1`, once per texture |
| `Resources/CyberHud/T_CyberspaceFlightReticle.png` | `Resources/CyberHud/make_flight_reticle.py` |
| `Resources/CyberHud/T_ICEDrillReticle_*.png` | `Resources/CyberHud/make_ice_drill_reticle.py` |
| `Resources/HudIcon/T_MediaIcon_UnreadMessages_VR.png` | `Resources/HudIcon/make_media_icon.ps1` |
| `Resources/ButtonAtlas/T_VRButtonLayout.png` (and `_preview.png`) | `Resources/ButtonAtlas/draw_vr_button_icons.py` |

`Resources/MenuGen/T_OptionsIcons_VR.png`, the two hand-edited cells
`Resources/ButtonAtlas/T_VRButtonLayout_Hand*.png` and the ring flipbooks in `Resources/WristVitals/`
hold no game pixels and stay in git.

The recordings `Resources/ArmAnimation/grenade_arm.json` and `mine_hold.json` are the game's own data too
and are not in git. `Resources/ArmAnimation/capture_arm_animation.py` records them from the running
game (see `Resources/ArmAnimation/README.md`).
