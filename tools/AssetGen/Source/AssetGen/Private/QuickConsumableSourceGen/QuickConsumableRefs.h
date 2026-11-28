#pragma once

#include "CoreMinimal.h"

class UEdGraph;

// Package paths of the class and of everything its graphs refer to.
namespace QuickConsumablePaths
{
constexpr const TCHAR* Source = TEXT("/Game/Mods/VRBody/InteractionSources/_BP_QuickConsumableSourceComponent");
constexpr const TCHAR* Parent = TEXT("/Game/Mods/VRBody/InteractionSources/_BP_InteractionSourceComponent");
constexpr const TCHAR* Hand = TEXT("/Game/Mods/VRBody/_BP_HandInteractionComponent");
constexpr const TCHAR* Character = TEXT("/Game/Blueprints/Characters/PAWN_SystemShockCharacter");
constexpr const TCHAR* HackerPawn = TEXT("/Game/Blueprints/Characters/Hacker/PAWN_Hacker_Simple");

// Dummies of the game's classes (chunk 0, never shipped). QuickConsumableDummies makes the
// missing ones and adds the members the class uses.
constexpr const TCHAR* ItemBase = TEXT("/Game/Blueprints/Inventory/ITEM_Base");
constexpr const TCHAR* Inventory = TEXT("/Game/Blueprints/Inventory/COMP_Inventory");
constexpr const TCHAR* Bag = TEXT("/Game/Blueprints/Inventory/InventoryBag");
constexpr const TCHAR* Consumable = TEXT("/Game/Blueprints/Inventory/Items/ITEM_ConsumableBase");
constexpr const TCHAR* DermalPatch = TEXT("/Game/Blueprints/Inventory/Items/Patches/ITEM_DermalPatch_Base");
constexpr const TCHAR* Medipatch = TEXT("/Game/Blueprints/Inventory/Items/Patches/PATCH_Medipatch");
constexpr const TCHAR* BatteryPack = TEXT("/Game/Blueprints/Inventory/Items/Batteries/ITEM_BatteryPack");
constexpr const TCHAR* ICadBattery = TEXT("/Game/Blueprints/Inventory/Items/Batteries/ITEM_ICadBattery");

// Stand-ins of the game's cues that the VR body puts into the sources' UseSounds.
constexpr const TCHAR* UseSounds[] = {
    TEXT("/Game/Sound/Interactable/Item/Interactable_Item_Dermal_Patch_Use_Cue"),
    TEXT("/Game/Sound/Interactable/Item/Interactable_Item_Dermal_Patch_Apply_Cue"),
    TEXT("/Game/Sound/Interactable/Item/BatteryPack/Interactable_Item_BatteryPack_Blue_Use_Cue"),
};

constexpr const TCHAR* StandardMacros = TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros");
} // namespace QuickConsumablePaths

// The classes and the macro that the generated graphs use, loaded once after the dummies exist.
struct FQuickConsumableRefs
{
    UClass* Parent = nullptr;
    UClass* Hand = nullptr;
    UClass* Character = nullptr;
    UClass* HackerPawn = nullptr;
    UClass* Inventory = nullptr;
    UClass* Bag = nullptr;
    UClass* Consumable = nullptr;
    UEdGraph* ForEachLoop = nullptr;
    UEdGraph* ForLoop = nullptr;

    // Loads everything. Logs each missing asset.
    bool Load();

    // The Blueprint class of a package path, or null (logged).
    static UClass* LoadClass(const TCHAR* PackagePath);
};
