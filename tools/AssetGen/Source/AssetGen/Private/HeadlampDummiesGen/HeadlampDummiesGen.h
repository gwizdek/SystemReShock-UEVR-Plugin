#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The chunk-0 dummies that the VR body's headlamp needs (documentation\pr\headlamp.md):
//
// - HARDWARE_VisionUnit_Base, its parents ITEM_UpgradeBase and ITEM_HardwareBase, and its
//   child HARDWARE_HeadLamp, empty, so the VR body can name the classes;
// - FindItem on the hand-made COMP_Inventory dummy;
// - SM_HeadLantern, a stand-in for the headlamp pickup's mesh: the engine's cylinder, 10 cm
//   high, so HeadlampMesh can name it.
//
// Existing dummies are kept, also with -Overwrite (see AssetGen/AssetGenDummy.h). The mesh
// stand-in is made again with -Overwrite.
namespace HeadlampDummiesGen
{
bool Generate(const FAssetGenContext& Context);
}
