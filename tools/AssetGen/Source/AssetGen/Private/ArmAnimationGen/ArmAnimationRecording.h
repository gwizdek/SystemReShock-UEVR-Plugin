#pragma once

#include "CoreMinimal.h"

// One recording made by Resources/ArmAnimation/capture_arm_animation.py: bones of the game's arm
// skeleton, each relative to its parent bone, sampled at even times over one montage.
struct FArmRecording
{
    // The montage's object path, for the log.
    FString Montage;
    // Seconds from the first frame to the last.
    float Length = 0.f;
    TArray<FName> Bones;
    // Frames[Frame][Bone], in the order of Bones.
    TArray<TArray<FTransform>> Frames;
};

namespace ArmAnimationRecording
{
// Reads Resources/ArmAnimation/<FileName> of the AssetGen plugin. Logs an error and returns false
// when the file is missing or does not hold a whole recording.
bool Load(const FString& FileName, FArmRecording& Out);
}
