#include "ExplosivesHandlerRefs.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGenLog.h"
#include "Animation/AnimSequence.h"
#include "Sound/SoundBase.h"

namespace
{
UClass* LoadBlueprintClass(const TCHAR* PackagePath)
{
    const FString ClassPath = AssetGenAsset::ObjectPath(PackagePath) + TEXT("_C");
    UClass* Class = LoadObject<UClass>(nullptr, *ClassPath);
    if (Class == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load class %s"), *ClassPath);
    }
    return Class;
}

template <class AssetType>
AssetType* LoadAsset(const TCHAR* PackagePath)
{
    AssetType* Asset = LoadObject<AssetType>(nullptr, *AssetGenAsset::ObjectPath(PackagePath));
    if (Asset == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load %s"), PackagePath);
    }
    return Asset;
}

// The graphs use the entries by value; a changed enum would make them set the wrong category.
bool CheckEntry(const UEnum* Enum, int64 Value, const TCHAR* DisplayName)
{
    const FString Found = Enum->GetDisplayNameTextByValue(Value).ToString();
    if (Found != DisplayName)
    {
        UE_LOG(LogAssetGen, Error, TEXT("%s value %lld is '%s', expected '%s'"), *Enum->GetName(), Value, *Found, DisplayName);
        return false;
    }
    return true;
}
} // namespace

bool FExplosivesRefs::Load()
{
    VRBody = LoadBlueprintClass(ExplosivesHandlerPaths::VRBody);
    Hand = LoadBlueprintClass(ExplosivesHandlerPaths::Hand);
    VRWeapon = LoadBlueprintClass(ExplosivesHandlerPaths::VRWeapon);
    Pawn = LoadBlueprintClass(ExplosivesHandlerPaths::Pawn);
    Explosive = LoadBlueprintClass(ExplosivesHandlerPaths::Explosive);
    MineManager = LoadBlueprintClass(ExplosivesHandlerPaths::MineManager);
    Category = LoadAsset<UEnum>(ExplosivesHandlerPaths::Category);
    StrikerSound = LoadAsset<USoundBase>(ExplosivesHandlerPaths::StrikerSound);
    GrenadeFoleySound = LoadAsset<USoundBase>(ExplosivesHandlerPaths::GrenadeFoleySound);
    MineFoleySound = LoadAsset<USoundBase>(ExplosivesHandlerPaths::MineFoleySound);
    BeepSound = LoadAsset<USoundBase>(ExplosivesHandlerPaths::BeepSound);
    ArmAnimation = LoadAsset<UAnimSequence>(ExplosivesHandlerPaths::ArmAnimation);

    const bool bLoaded = VRBody && Hand && VRWeapon && Pawn && Explosive && MineManager && Category
        && StrikerSound && GrenadeFoleySound && MineFoleySound && BeepSound && ArmAnimation;
    if (!bLoaded)
    {
        return false;
    }
    return CheckEntry(Category, ExplosivesItemCategory::None, TEXT("None"))
        && CheckEntry(Category, ExplosivesItemCategory::HandheldGrenade, TEXT("HandheldGrenade"))
        && CheckEntry(Category, ExplosivesItemCategory::HandheldProximityMine, TEXT("HandheldProximityMine"));
}
