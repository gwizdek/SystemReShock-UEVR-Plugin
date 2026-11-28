#pragma once

#include "CoreMinimal.h"

// The dummies of the game's inventory classes that _BP_QuickConsumableSourceComponent and the VR
// body use: InventoryBag, ITEM_ConsumableBase and the four item classes of the quick slots, and
// three members of the hand-made COMP_Inventory dummy, and empty stand-ins of the use sound cues. A dummy holds only the members the mod
// uses, with the game's names, parameters and pure flags, and is saved in chunk 0, which is never
// shipped. In the game the real class is loaded instead.
//
// An existing dummy is kept, also with -Overwrite, because other dummies and the mod's
// Blueprints refer to it (COMP_HackerInventory is a child of COMP_Inventory). Only the members
// it lacks are added, so a second run changes nothing.
namespace QuickConsumableDummies
{
bool Generate();
}
