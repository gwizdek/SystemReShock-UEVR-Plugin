#include "ArmAnimationMirror.h"

#include "AssetGenLog.h"
#include "ReferenceSkeleton.h"

namespace
{
const FName ArmMirrorLeftHand(TEXT("LeftHand"));
const FName ArmMirrorRightHand(TEXT("RightHand"));

TArray<FMatrix> ArmMirrorComponentPose(const FReferenceSkeleton& RefSkeleton)
{
    const TArray<FTransform>& Local = RefSkeleton.GetRefBonePose();
    TArray<FMatrix> Component;
    Component.SetNum(Local.Num());
    for (int32 Index = 0; Index < Local.Num(); ++Index)
    {
        const int32 Parent = RefSkeleton.GetParentIndex(Index);
        const FMatrix LocalMatrix = Local[Index].ToMatrixWithScale();
        Component[Index] = Parent == INDEX_NONE ? LocalMatrix : LocalMatrix * Component[Parent];
    }
    return Component;
}

// The axis on which the two hands lie on opposite sides, or INDEX_NONE.
int32 ArmMirrorLateralAxis(const FVector& Left, const FVector& Right)
{
    int32 Axis = 0;
    for (int32 Candidate = 1; Candidate < 3; ++Candidate)
    {
        if (FMath::Abs(Left[Candidate] - Right[Candidate]) > FMath::Abs(Left[Axis] - Right[Axis])) Axis = Candidate;
    }
    return Left[Axis] * Right[Axis] < 0.f ? Axis : INDEX_NONE;
}
} // namespace

bool FArmAnimationMirror::Init(const FReferenceSkeleton& InRefSkeleton)
{
    RefSkeleton = &InRefSkeleton;
    RefComponent = ArmMirrorComponentPose(InRefSkeleton);
    const int32 Left = InRefSkeleton.FindBoneIndex(ArmMirrorLeftHand);
    const int32 Right = InRefSkeleton.FindBoneIndex(ArmMirrorRightHand);
    if (Left == INDEX_NONE || Right == INDEX_NONE)
    {
        UE_LOG(LogAssetGen, Error, TEXT("The skeleton has no LeftHand and RightHand to mirror between"));
        return false;
    }
    const FVector LeftPosition = RefComponent[Left].GetOrigin();
    const FVector RightPosition = RefComponent[Right].GetOrigin();
    const int32 Axis = ArmMirrorLateralAxis(LeftPosition, RightPosition);
    if (Axis == INDEX_NONE)
    {
        UE_LOG(LogAssetGen, Error, TEXT("LeftHand %s and RightHand %s are not on opposite sides of an axis"),
            *LeftPosition.ToString(), *RightPosition.ToString());
        return false;
    }
    Reflection = FMatrix::Identity;
    Reflection.M[Axis][Axis] = -1.f;
    UE_LOG(LogAssetGen, Display, TEXT("Mirroring across component axis %d: LeftHand %s, RightHand %s"),
        Axis, *LeftPosition.ToString(), *RightPosition.ToString());
    return true;
}

FName FArmAnimationMirror::LeftName(FName RightBone)
{
    const FString Name = RightBone.ToString();
    return Name.StartsWith(TEXT("Right"), ESearchCase::CaseSensitive) ? FName(*(TEXT("Left") + Name.RightChop(5))) : NAME_None;
}

bool FArmAnimationMirror::Flip(int32 RightIndex, FMatrix& Out) const
{
    const FName Name = RefSkeleton->GetBoneName(RightIndex);
    const FName Partner = LeftName(Name);
    const int32 LeftIndex = Partner.IsNone() ? RightIndex : RefSkeleton->FindBoneIndex(Partner);
    if (LeftIndex == INDEX_NONE) return false;
    Out = RefComponent[LeftIndex] * Reflection * RefComponent[RightIndex].Inverse();
    return true;
}

bool FArmAnimationMirror::MirrorAttached(FName RightBone, const FTransform& InRightBone, FTransform& OutInLeftBone) const
{
    const int32 Bone = RefSkeleton != nullptr ? RefSkeleton->FindBoneIndex(RightBone) : INDEX_NONE;
    FMatrix BoneFlip;
    if (Bone == INDEX_NONE || LeftName(RightBone).IsNone() || !Flip(Bone, BoneFlip))
    {
        UE_LOG(LogAssetGen, Error, TEXT("No left partner for %s"), *RightBone.ToString());
        return false;
    }
    FMatrix ObjectFlip = FMatrix::Identity;
    ObjectFlip.M[0][0] = -1.f;
    OutInLeftBone = FTransform(ObjectFlip * InRightBone.ToMatrixWithScale() * BoneFlip.Inverse());
    OutInLeftBone.NormalizeRotation();
    return true;
}

bool FArmAnimationMirror::MirrorLocal(FName RightBone, const FTransform& RightLocal, FTransform& OutLeftLocal) const
{
    const int32 Bone = RefSkeleton != nullptr ? RefSkeleton->FindBoneIndex(RightBone) : INDEX_NONE;
    const int32 Parent = Bone != INDEX_NONE ? RefSkeleton->GetParentIndex(Bone) : INDEX_NONE;
    FMatrix BoneFlip, ParentFlip;
    if (Parent == INDEX_NONE || !Flip(Bone, BoneFlip) || !Flip(Parent, ParentFlip))
    {
        UE_LOG(LogAssetGen, Error, TEXT("No left partner for %s or its parent"), *RightBone.ToString());
        return false;
    }
    const FMatrix Left = BoneFlip * RightLocal.ToMatrixWithScale() * ParentFlip.Inverse();
    if (Left.Determinant() <= 0.f)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Mirroring %s gave a reflected transform"), *RightBone.ToString());
        return false;
    }
    OutLeftLocal = FTransform(Left);
    OutLeftLocal.NormalizeRotation();
    return true;
}
