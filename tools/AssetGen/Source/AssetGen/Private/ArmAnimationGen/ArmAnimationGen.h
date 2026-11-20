#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The left hand's grenade arm animation on the VR rig (chunk 10), made from the game's grenade
// arm montage as Resources/ArmAnimation/capture_arm_animation.py recorded it from the running
// game. The right finger tracks are mirrored onto the left fingers; the tracks of Prop1 to Prop8,
// the grenade's own parts, are kept as they are. See Resources/ArmAnimation/README.md and
// documentation\pr\offhand-explosives.md, "The arm animation in the left hand".
namespace ArmAnimationGen
{
bool Generate(const FAssetGenContext& Context);
}
