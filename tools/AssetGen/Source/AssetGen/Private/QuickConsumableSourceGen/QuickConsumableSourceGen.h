#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// _BP_QuickConsumableSourceComponent (chunk 10): the interaction source of a quick consumable
// slot on the VR body (the medipatch on the right upper arm, the battery on the left chest). It
// finds the stack in the inventory, shows its mesh, lets the hand go when the stack is gone, and
// uses one item. It first makes the dummies of the game's inventory classes it needs
// (QuickConsumableDummies.h). documentation\pr\quick-consumables-blueprints.md ("New class")
// describes its members. _BP_VRBody and the plugin use them by these names, so they are kept
// stable.
namespace QuickConsumableSourceGen
{
bool Generate(const FAssetGenContext& Context);
}
