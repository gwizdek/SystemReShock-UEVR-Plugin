#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// _BP_ExplosivesHandlerComponent (chunk 10): the component under each motion controller that
// takes an explosive from the VR body's slot, shows it in the offhand, arms it with the sounds
// and the fuse beep, and lets go of it. Its members and graphs follow Step A of
// documentation\pr\offhand-explosives-bp-plan-handler.md. _BP_HandInteractionComponent and
// _BP_VRBody reference it by these names, so they are kept stable.
namespace ExplosivesHandlerGen
{
bool Generate(const FAssetGenContext& Context);
}
