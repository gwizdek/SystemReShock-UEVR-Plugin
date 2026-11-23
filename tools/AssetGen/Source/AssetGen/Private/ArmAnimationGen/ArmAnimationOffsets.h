#pragma once

#include "CoreMinimal.h"

class FArmAnimationMirror;
class USkeletalMesh;
struct FArmRecording;

// An explosive's offset in the right hand, at RightHandGunSocket, as the anim BP's
// GetDefaultParams returns it.
struct FArmRightOffset
{
    const TCHAR* Object;
    FTransform Offset;
};

// The offsets of the explosive meshes in the VR rig's hands: RightHandGunSocket for the right
// hand, LeftHandItemSocket for the left hand. The left offset is the mirror of the right one, with
// the object's own X axis turned around. The generator only logs them: they are copied by hand
// into the Blueprints that attach the meshes (see Resources/ArmAnimation/README.md).
namespace ArmAnimationOffsets
{
// The game's grip from a hold recording: the object's bone relative to the game's right hand, as
// the right offset and its mirror. False when the recording has no held object or a socket is
// missing.
bool LogHeldPropOffsets(const USkeletalMesh* Mesh, const FArmAnimationMirror& Mirror, const FArmRecording& Recording);

// The mirror of each right offset. False when a socket is missing.
bool LogMirroredOffsets(const USkeletalMesh* Mesh, const FArmAnimationMirror& Mirror, TArrayView<const FArmRightOffset> Offsets);
}
