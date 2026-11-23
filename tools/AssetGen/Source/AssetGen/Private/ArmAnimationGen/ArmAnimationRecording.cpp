#include "ArmAnimationRecording.h"

#include "AssetGenLog.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
constexpr const TCHAR* ArmRecordingFolder = TEXT("Resources/ArmAnimation");

bool ArmRecordingVector(const TSharedPtr<FJsonObject>& Key, const TCHAR* Field, int32 Count, TArray<double>& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!Key->TryGetArrayField(Field, Values) || Values->Num() != Count) return false;
    Out.Reset();
    for (const TSharedPtr<FJsonValue>& Value : *Values) Out.Add(Value->AsNumber());
    return true;
}

// {"t": [x, y, z], "r": [x, y, z, w], "s": [x, y, z]}
bool ArmRecordingTransform(const TSharedPtr<FJsonValue>& Value, FTransform& Out)
{
    const TSharedPtr<FJsonObject> Key = Value.IsValid() ? Value->AsObject() : nullptr;
    TArray<double> T, R, S;
    if (!Key.IsValid() || !ArmRecordingVector(Key, TEXT("t"), 3, T) || !ArmRecordingVector(Key, TEXT("r"), 4, R) ||
        !ArmRecordingVector(Key, TEXT("s"), 3, S))
    {
        return false;
    }
    const FQuat Rotation = FQuat(R[0], R[1], R[2], R[3]).GetNormalized();
    Out = FTransform(Rotation, FVector(T[0], T[1], T[2]), FVector(S[0], S[1], S[2]));
    return true;
}

bool ArmRecordingFrames(const TSharedPtr<FJsonObject>& Root, int32 BoneCount, TArray<TArray<FTransform>>& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Frames = nullptr;
    if (!Root->TryGetArrayField(TEXT("frames"), Frames) || Frames->Num() < 2) return false;
    for (const TSharedPtr<FJsonValue>& FrameValue : *Frames)
    {
        const TArray<TSharedPtr<FJsonValue>>& Keys = FrameValue->AsArray();
        if (Keys.Num() != BoneCount) return false;
        TArray<FTransform>& Frame = Out.AddDefaulted_GetRef();
        for (const TSharedPtr<FJsonValue>& Key : Keys)
        {
            if (!ArmRecordingTransform(Key, Frame.AddDefaulted_GetRef())) return false;
        }
    }
    return true;
}

// {"bone": name, "hand": name, "boneComponent": transform, "handComponent": transform}, optional.
bool ArmRecordingHeldProp(const TSharedPtr<FJsonObject>& Root, FArmRecording& Out)
{
    const TSharedPtr<FJsonObject>* Held = nullptr;
    if (!Root->TryGetObjectField(TEXT("heldProp"), Held)) return true;
    FArmHeldProp Prop;
    FString Bone, Hand;
    if (!(*Held)->TryGetStringField(TEXT("bone"), Bone) || !(*Held)->TryGetStringField(TEXT("hand"), Hand) ||
        !ArmRecordingTransform((*Held)->TryGetField(TEXT("boneComponent")), Prop.BoneComponent) ||
        !ArmRecordingTransform((*Held)->TryGetField(TEXT("handComponent")), Prop.HandComponent))
    {
        return false;
    }
    Prop.Bone = FName(*Bone);
    Prop.Hand = FName(*Hand);
    Out.HeldProp = Prop;
    return true;
}

bool ArmRecordingParse(const FString& Text, FArmRecording& Out)
{
    TSharedPtr<FJsonObject> Root;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return false;
    double Length = 0.0;
    const TArray<TSharedPtr<FJsonValue>>* Bones = nullptr;
    if (!Root->TryGetNumberField(TEXT("length"), Length) || !Root->TryGetArrayField(TEXT("bones"), Bones)) return false;
    Root->TryGetStringField(TEXT("animation"), Out.Animation);
    Out.Length = static_cast<float>(Length);
    for (const TSharedPtr<FJsonValue>& Bone : *Bones) Out.Bones.Add(FName(*Bone->AsString()));
    return Out.Length > 0.f && ArmRecordingFrames(Root, Out.Bones.Num(), Out.Frames) && ArmRecordingHeldProp(Root, Out);
}
} // namespace

namespace ArmAnimationRecording
{
bool Load(const FString& FileName, FArmRecording& Out)
{
    TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("AssetGen"));
    const FString File = Plugin.IsValid() ? Plugin->GetBaseDir() / ArmRecordingFolder / FileName : FString();
    FString Text;
    if (File.IsEmpty() || !FFileHelper::LoadFileToString(Text, *File))
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot read %s. Record it first with %s/capture_arm_animation.py."), *File, ArmRecordingFolder);
        return false;
    }
    if (!ArmRecordingParse(Text, Out))
    {
        UE_LOG(LogAssetGen, Error, TEXT("%s is not a whole arm recording"), *File);
        return false;
    }
    UE_LOG(LogAssetGen, Display, TEXT("Read %s: %d frames over %.3f s, %d bones, from %s"),
        *File, Out.Frames.Num(), Out.Length, Out.Bones.Num(), *Out.Animation);
    return true;
}
} // namespace ArmAnimationRecording
