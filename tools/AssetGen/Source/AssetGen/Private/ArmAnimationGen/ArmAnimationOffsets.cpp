#include "ArmAnimationOffsets.h"

#include "ArmAnimationMirror.h"
#include "ArmAnimationRecording.h"
#include "AssetGenLog.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Misc/PackageName.h"

namespace
{
const FName HeldPropRightHand(TEXT("RightHand"));
const FName HeldPropRightSocket(TEXT("RightHandGunSocket"));
const FName HeldPropLeftSocket(TEXT("LeftHandItemSocket"));

// Each socket relative to its hand bone.
struct FHeldPropSockets
{
    FTransform Right;
    FTransform Left;
};

// The socket relative to its hand bone. False when the mesh has no such socket on that bone.
bool HeldPropSocket(const USkeletalMesh* Mesh, FName Socket, FName Hand, FTransform& Out)
{
    const USkeletalMeshSocket* Found = Mesh->FindSocket(Socket);
    if (Found == nullptr || Found->BoneName != Hand)
    {
        UE_LOG(LogAssetGen, Error, TEXT("%s has no socket %s on %s"), *Mesh->GetName(), *Socket.ToString(), *Hand.ToString());
        return false;
    }
    Out = Found->GetSocketLocalTransform();
    return true;
}

bool HeldPropSockets(const USkeletalMesh* Mesh, FHeldPropSockets& Out)
{
    return HeldPropSocket(Mesh, HeldPropRightSocket, HeldPropRightHand, Out.Right) &&
           HeldPropSocket(Mesh, HeldPropLeftSocket, FArmAnimationMirror::LeftName(HeldPropRightHand), Out.Left);
}

// Logs the offset as the editor shows it and as a transform default for the AssetGen generators
// ("location|pitch,yaw,roll|scale").
void LogHeldPropOffset(const FString& Object, FName Socket, const FTransform& Offset)
{
    const FVector L = Offset.GetLocation();
    const FRotator R = Offset.Rotator();
    UE_LOG(LogAssetGen, Display,
        TEXT("%s at %s: location (%.2f, %.2f, %.2f), rotation X %.2f, Y %.2f, Z %.2f; default %.2f,%.2f,%.2f|%.2f,%.2f,%.2f|1,1,1"),
        *Object, *Socket.ToString(), L.X, L.Y, L.Z, R.Roll, R.Pitch, R.Yaw, L.X, L.Y, L.Z, R.Pitch, R.Yaw, R.Roll);
}

// Logs an object given relative to the right hand at the right socket and, mirrored, at the left
// socket.
bool LogBothHands(const FArmAnimationMirror& Mirror, const FHeldPropSockets& Sockets, const FString& Object,
                  const FTransform& InRightHand)
{
    FTransform InLeftHand;
    if (!Mirror.MirrorAttached(HeldPropRightHand, InRightHand, InLeftHand)) return false;
    LogHeldPropOffset(Object, HeldPropRightSocket, InRightHand.GetRelativeTransform(Sockets.Right));
    LogHeldPropOffset(Object, HeldPropLeftSocket, InLeftHand.GetRelativeTransform(Sockets.Left));
    return true;
}
} // namespace

namespace ArmAnimationOffsets
{
bool LogHeldPropOffsets(const USkeletalMesh* Mesh, const FArmAnimationMirror& Mirror, const FArmRecording& Recording)
{
    if (!Recording.HeldProp.IsSet() || Recording.HeldProp->Hand != HeldPropRightHand)
    {
        UE_LOG(LogAssetGen, Error, TEXT("The recording of %s has no object held by %s"), *Recording.Animation,
            *HeldPropRightHand.ToString());
        return false;
    }
    const FArmHeldProp& Held = Recording.HeldProp.GetValue();
    FHeldPropSockets Sockets;
    if (!HeldPropSockets(Mesh, Sockets)) return false;
    const FString Object = FString::Printf(TEXT("The game's grip (%s in %s)"), *Held.Bone.ToString(),
        *FPackageName::ObjectPathToObjectName(Recording.Animation));
    return LogBothHands(Mirror, Sockets, Object, Held.BoneComponent.GetRelativeTransform(Held.HandComponent));
}

bool LogMirroredOffsets(const USkeletalMesh* Mesh, const FArmAnimationMirror& Mirror, TArrayView<const FArmRightOffset> Offsets)
{
    FHeldPropSockets Sockets;
    if (!HeldPropSockets(Mesh, Sockets)) return false;
    for (const FArmRightOffset& Right : Offsets)
    {
        if (!LogBothHands(Mirror, Sockets, Right.Object, Right.Offset * Sockets.Right)) return false;
    }
    return true;
}
} // namespace ArmAnimationOffsets
