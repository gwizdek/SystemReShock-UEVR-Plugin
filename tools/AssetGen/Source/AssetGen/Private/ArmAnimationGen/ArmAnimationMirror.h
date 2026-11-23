#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

// Mirrors a right-hand bone's local transform onto its left-hand partner, for a skeleton whose
// left and right sides mirror each other in the reference pose (bone "RightX" pairs with
// "LeftX"; a bone in the middle, such as Spine2, is its own partner).
//
// The mirror plane is the component-space plane between LeftHand and RightHand. For each pair the
// reference pose gives a fixed axis flip F = RefLeft * Reflection * RefRight^-1 (component
// space, row vectors as in Unreal). A left bone then gets
//     LeftLocal = F(bone) * RightLocal * F(parent)^-1,
// which needs no assumption about how the rig's bone axes are set up, and which gives the
// left reference pose for the right reference pose.
class FArmAnimationMirror
{
public:
    // Finds the mirror plane. False when LeftHand or RightHand is missing or they do not lie on
    // opposite sides of one axis.
    bool Init(const FReferenceSkeleton& InRefSkeleton);

    // "RightHandIndex1" -> "LeftHandIndex1". None for a name that does not start with "Right".
    static FName LeftName(FName RightBone);

    // False when the bone has no parent or a "Right" bone has no left partner.
    bool MirrorLocal(FName RightBone, const FTransform& RightLocal, FTransform& OutLeftLocal) const;

    // Mirrors an object held by a right bone, given relative to that bone, onto the left partner:
    //     InLeftBone = ObjectFlip * InRightBone * F(bone)^-1,
    // with ObjectFlip turning the object's own X axis around, so that the result is a rotation and
    // not a reflection. False when the bone has no left partner.
    bool MirrorAttached(FName RightBone, const FTransform& InRightBone, FTransform& OutInLeftBone) const;

private:
    bool Flip(int32 RightIndex, FMatrix& Out) const;

    const FReferenceSkeleton* RefSkeleton = nullptr;
    // Component-space reference pose, per bone index.
    TArray<FMatrix> RefComponent;
    FMatrix Reflection = FMatrix::Identity;
};
