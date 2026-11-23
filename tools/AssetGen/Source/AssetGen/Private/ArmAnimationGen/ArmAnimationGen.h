#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The VR rig's hand animations made from the game's own (chunk 10), as
// Resources/ArmAnimation/capture_arm_animation.py recorded them from the running game:
// - CHA_Hand_GrenadeArm_Left, the grenade arm montage. The right finger tracks are mirrored onto
//   the left fingers; the tracks of Prop1 to Prop8, the grenade's own parts, are kept as they are;
// - CHA_Hand_ProxMineHold_Right and _Left, the proximity mine's hold pose, as recorded and mirrored.
// It also logs the game's grip on the mine and the left mirror of the explosives' right offsets.
// See Resources/ArmAnimation/README.md.
namespace ArmAnimationGen
{
bool Generate(const FAssetGenContext& Context);
}
