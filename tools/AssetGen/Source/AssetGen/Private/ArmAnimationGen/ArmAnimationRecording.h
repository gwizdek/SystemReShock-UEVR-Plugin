#pragma once

#include "CoreMinimal.h"

// Where a hold recording's held object sits: the bone that the object's mesh follows and the hand
// that holds it, both in the arms' component space at the first frame.
struct FArmHeldProp
{
    FName Bone;
    FName Hand;
    FTransform BoneComponent;
    FTransform HandComponent;
};

// One recording made by Resources/ArmAnimation/capture_arm_animation.py: bones of the game's arm
// skeleton, each relative to its parent bone, sampled at even times over one animation.
struct FArmRecording
{
    // The animation's object path, for the log.
    FString Animation;
    // Seconds from the first frame to the last.
    float Length = 0.f;
    TArray<FName> Bones;
    // Frames[Frame][Bone], in the order of Bones.
    TArray<TArray<FTransform>> Frames;
    // Set by a hold recording only.
    TOptional<FArmHeldProp> HeldProp;
};

namespace ArmAnimationRecording
{
// Reads Resources/ArmAnimation/<FileName> of the AssetGen plugin. Logs an error and returns false
// when the file is missing or does not hold a whole recording.
bool Load(const FString& FileName, FArmRecording& Out);
}
