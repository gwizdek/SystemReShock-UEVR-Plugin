#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// _BP_ExplosivesHandlerComponent (chunk 10): the component under each motion controller that
// takes an explosive from the VR body's slot, shows it in the offhand, arms it with the sounds
// and the fuse beep, and lets go of it. documentation\explosives.md ("The explosives handler")
// describes its members and graphs. _BP_HandInteractionComponent and
// _BP_VRBody reference it by these names, so they are kept stable.
namespace ExplosivesHandlerGen
{
bool Generate(const FAssetGenContext& Context);
}
