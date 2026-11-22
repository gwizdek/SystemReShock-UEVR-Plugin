#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The material of the explosive slot's placeholder. While the left hand holds an explosive, the
// slot shows that explosive in this material, as a sign that a grip release there puts it back
// (documentation\pr\offhand-explosives-bp-plan-handler.md, Step I).
//
// MI_ExplosiveSlotPlaceholder (chunk 10) is an instance of the game's M_Pickup_Restoratives_Depth,
// the glow of the cyberspace restorative pickup: additive, unlit, with the depth test, and usable
// on skeletal meshes. Its one parameter, Glow_Color, makes it dim and blue. The parent is a
// stand-in at the game's path in chunk 0, never shipped: in the game the instance runs on the
// game's own material.
namespace SlotPlaceholderGen
{
bool Generate(const FAssetGenContext& Context);
}
