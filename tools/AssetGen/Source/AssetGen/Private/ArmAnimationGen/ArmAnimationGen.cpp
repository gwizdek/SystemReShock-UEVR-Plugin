#include "ArmAnimationGen.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "ArmAnimationMirror.h"
#include "ArmAnimationOffsets.h"
#include "ArmAnimationRecording.h"
#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGenLog.h"

namespace
{
constexpr const TCHAR* ArmSkeletonPath = TEXT("/Game/Mods/VRBody/_CH_Hacker_Rig_Skeleton._CH_Hacker_Rig_Skeleton");
// The VR rig's mesh, for the sockets that hold the explosives.
constexpr const TCHAR* ArmMeshPath = TEXT("/Game/Mods/VRBody/_CH_Hacker_Rig._CH_Hacker_Rig");
constexpr const TCHAR* MineHoldRecording = TEXT("mine_hold.json");

// One sequence made from one recording.
struct FArmSequenceSpec
{
    const TCHAR* PackagePath;
    const TCHAR* RecordingFile;
    // True: the right finger tracks become left finger tracks, mirrored. False: kept as recorded.
    bool bMirrorToLeft;
};

const FArmSequenceSpec ArmSequences[] = {
    { TEXT("/Game/Mods/VRBody/HandAnimations/CHA_Hand_GrenadeArm_Left"), TEXT("grenade_arm.json"), true },
    { TEXT("/Game/Mods/VRBody/HandAnimations/CHA_Hand_ProxMineHold_Right"), MineHoldRecording, false },
    { TEXT("/Game/Mods/VRBody/HandAnimations/CHA_Hand_ProxMineHold_Left"), MineHoldRecording, true },
};

// The right offsets that ANIMBP_FragGrenade and ANIMBP_ProximityMine return from GetDefaultParams,
// at RightHandGunSocket. Keep them the same as the Blueprints by hand. The mine's is the mirror of
// the left hand's HeldMineOffset, which was tuned by eye in the game: the game's own place for the
// mine sticks out between the VR fingers.
const FArmRightOffset ExplosiveRightOffsets[] = {
    { TEXT("Frag grenade (ANIMBP_FragGrenade)"), FTransform(FRotator(-10.f, 0.f, 1.1f), FVector(-1.7f, -1.f, -2.8f)) },
    { TEXT("Proximity mine (ANIMBP_ProximityMine)"), FTransform(FRotator(44.79f, -4.32f, 101.62f), FVector(2.43f, -0.80f, -1.06f)) },
};

// What the tracks of one sequence come from. Mirror is null when the tracks stay as recorded.
struct FArmTrackSource
{
    const FArmRecording& Recording;
    const FArmAnimationMirror* Mirror;
};

// The mod's own hand poses, made by hand in left and right pairs. The mirror is compared with
// them and the difference is logged. They are not exact mirrors of each other, so a difference
// is no error.
constexpr const TCHAR* ArmMirrorCheckFolder = TEXT("/Game/Mods/VRBody/HandAnimations/");
constexpr const TCHAR* ArmMirrorCheckPoses[] = { TEXT("CHA_Hand_Grab"), TEXT("CHA_Hand_CanGrab"), TEXT("CHA_Hand_Pointing") };
constexpr const TCHAR* ArmMirrorCheckFingers[] = { TEXT("Thumb"), TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Pinky") };

bool IsRightBone(FName Bone)
{
    return !FArmAnimationMirror::LeftName(Bone).IsNone();
}

// One bone's keys over all frames: with a mirror, a right bone mirrored onto its left partner;
// any other bone as recorded.
bool ArmTrack(const FArmTrackSource& Source, int32 BoneIndex, FName& OutBone, FRawAnimSequenceTrack& OutTrack)
{
    const FName Bone = Source.Recording.Bones[BoneIndex];
    const bool bMirror = Source.Mirror != nullptr && IsRightBone(Bone);
    OutBone = bMirror ? FArmAnimationMirror::LeftName(Bone) : Bone;
    for (const TArray<FTransform>& Frame : Source.Recording.Frames)
    {
        FTransform Key = Frame[BoneIndex];
        if (bMirror && !Source.Mirror->MirrorLocal(Bone, Frame[BoneIndex], Key)) return false;
        OutTrack.PosKeys.Add(Key.GetTranslation());
        OutTrack.RotKeys.Add(Key.GetRotation());
        OutTrack.ScaleKeys.Add(Key.GetScale3D());
    }
    return true;
}

UAnimSequence* NewArmSequence(USkeleton* Skeleton, const FString& PackagePath, const FArmRecording& Recording)
{
    UPackage* Package = AssetGenAsset::NewPackage(PackagePath);
    const FString Name = AssetGenAsset::NameOf(PackagePath);
    AssetGenAsset::Evict(Package, Name);
    UAnimSequence* Sequence = NewObject<UAnimSequence>(Package, *Name, RF_Public | RF_Standalone);
    Sequence->SetSkeleton(Skeleton);
    Sequence->SetRawNumberOfFrame(Recording.Frames.Num());
    Sequence->SequenceLength = Recording.Length;
    const float FrameRate = (Recording.Frames.Num() - 1) / Recording.Length;
    Sequence->ImportFileFramerate = FrameRate;
    Sequence->ImportResampleFramerate = FMath::RoundToInt(FrameRate);
    return Sequence;
}

bool AddArmTracks(UAnimSequence* Sequence, const FArmTrackSource& Source)
{
    for (int32 BoneIndex = 0; BoneIndex < Source.Recording.Bones.Num(); ++BoneIndex)
    {
        FName Bone;
        FRawAnimSequenceTrack Track;
        if (!ArmTrack(Source, BoneIndex, Bone, Track)) return false;
        if (Sequence->AddNewRawTrack(Bone, &Track) == INDEX_NONE)
        {
            UE_LOG(LogAssetGen, Error, TEXT("%s has no bone %s"), *Sequence->GetSkeleton()->GetName(), *Bone.ToString());
            return false;
        }
    }
    // Not PostProcessSequence: it starts an async recompression, which may still run when the
    // package is saved right after.
    Sequence->MarkRawDataAsModified();
    Sequence->RequestSyncAnimRecompression();
    return true;
}

bool MakeArmSequence(const FAssetGenContext& Context, USkeleton* Skeleton, const FArmAnimationMirror& Mirror,
                     const FArmSequenceSpec& Spec)
{
    if (AssetGenAsset::Exists(Spec.PackagePath) && !Context.bOverwrite)
    {
        return AssetGenAsset::LoadExisting<UAnimSequence>(Spec.PackagePath) != nullptr;
    }
    FArmRecording Recording;
    if (!ArmAnimationRecording::Load(Spec.RecordingFile, Recording)) return false;
    UAnimSequence* Sequence = NewArmSequence(Skeleton, Spec.PackagePath, Recording);
    if (!AddArmTracks(Sequence, { Recording, Spec.bMirrorToLeft ? &Mirror : nullptr })) return false;
    UE_LOG(LogAssetGen, Display, TEXT("%s: %d tracks, %d frames, %.3f s"),
        Spec.PackagePath, Sequence->GetRawAnimationData().Num(), Recording.Frames.Num(), Recording.Length);
    return AssetGenAsset::Save(Sequence, { AssetGen::ModChunk });
}

// Logs the game's grip on the mine and the left mirror of each explosive's right offset; the
// offsets go into the Blueprints by hand.
bool LogExplosiveOffsets(const FArmAnimationMirror& Mirror)
{
    const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, ArmMeshPath);
    FArmRecording Recording;
    if (Mesh == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load %s"), ArmMeshPath);
        return false;
    }
    return ArmAnimationRecording::Load(MineHoldRecording, Recording) &&
           ArmAnimationOffsets::LogHeldPropOffsets(Mesh, Mirror, Recording) &&
           ArmAnimationOffsets::LogMirroredOffsets(Mesh, Mirror, ExplosiveRightOffsets);
}
} // namespace

namespace ArmAnimationCheck
{
// The first key of a bone in a sequence, or the reference pose when the sequence has no track.
FTransform FirstKey(const UAnimSequence* Sequence, FName Bone)
{
    const int32 Track = Sequence->GetAnimationTrackNames().IndexOfByKey(Bone);
    if (Track == INDEX_NONE)
    {
        const FReferenceSkeleton& Ref = Sequence->GetSkeleton()->GetReferenceSkeleton();
        return Ref.GetRefBonePose()[Ref.FindBoneIndex(Bone)];
    }
    const FRawAnimSequenceTrack& Keys = Sequence->GetRawAnimationData()[Track];
    const FVector Scale = Keys.ScaleKeys.Num() > 0 ? Keys.ScaleKeys[0] : FVector::OneVector;
    return FTransform(Keys.RotKeys[0], Keys.PosKeys[0], Scale);
}

bool IsRightFinger(FName Bone)
{
    const FString Name = Bone.ToString();
    if (!Name.StartsWith(TEXT("Right"), ESearchCase::CaseSensitive)) return false;
    for (const TCHAR* Finger : ArmMirrorCheckFingers)
    {
        if (Name.Contains(Finger)) return true;
    }
    return false;
}

const UAnimSequence* LoadPose(const FString& Name, const TCHAR* Side, const USkeleton* Skeleton)
{
    const FString Asset = Name + Side;
    const UAnimSequence* Pose = LoadObject<UAnimSequence>(nullptr, *(ArmMirrorCheckFolder + Asset + TEXT(".") + Asset));
    return Pose != nullptr && Pose->GetSkeleton() == Skeleton ? Pose : nullptr;
}

// Mirrors the finger tracks of one right pose and logs the largest distance to the left pose.
void AgainstPosePair(const USkeleton* Skeleton, const FArmAnimationMirror& Mirror, const FString& Name)
{
    const UAnimSequence* Right = LoadPose(Name, TEXT("_Right"), Skeleton);
    const UAnimSequence* Left = LoadPose(Name, TEXT("_Left"), Skeleton);
    if (Right == nullptr || Left == nullptr)
    {
        UE_LOG(LogAssetGen, Warning, TEXT("Mirror check: %s_Left or _Right is missing or on another skeleton"), *Name);
        return;
    }
    float Worst = 0.f;
    FName WorstBone;
    for (const FName Bone : Right->GetAnimationTrackNames())
    {
        FTransform Mirrored;
        if (!IsRightFinger(Bone) || !Mirror.MirrorLocal(Bone, FirstKey(Right, Bone), Mirrored)) continue;
        const FName LeftBone = FArmAnimationMirror::LeftName(Bone);
        const float Degrees = FMath::RadiansToDegrees(Mirrored.GetRotation().AngularDistance(FirstKey(Left, LeftBone).GetRotation()));
        if (Degrees > Worst) { Worst = Degrees; WorstBone = LeftBone; }
    }
    UE_LOG(LogAssetGen, Display, TEXT("Mirror check: %s, mirrored right fingers are at most %.1f degrees from the left pose (%s)"),
        *Name, Worst, *WorstBone.ToString());
}
} // namespace ArmAnimationCheck

namespace ArmAnimationGen
{
bool Generate(const FAssetGenContext& Context)
{
    USkeleton* Skeleton = LoadObject<USkeleton>(nullptr, ArmSkeletonPath);
    if (Skeleton == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load %s"), ArmSkeletonPath);
        return false;
    }
    FArmAnimationMirror Mirror;
    if (!Mirror.Init(Skeleton->GetReferenceSkeleton())) return false;
    for (const TCHAR* Pose : ArmMirrorCheckPoses) ArmAnimationCheck::AgainstPosePair(Skeleton, Mirror, Pose);
    for (const FArmSequenceSpec& Spec : ArmSequences)
    {
        if (!MakeArmSequence(Context, Skeleton, Mirror, Spec)) return false;
    }
    return LogExplosiveOffsets(Mirror);
}
} // namespace ArmAnimationGen
