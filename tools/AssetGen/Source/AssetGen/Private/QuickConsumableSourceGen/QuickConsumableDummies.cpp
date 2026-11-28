#include "QuickConsumableDummies.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenDummy.h"
#include "AssetGenLog.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "MenuGen/MenuGenTypes.h"
#include "QuickConsumableRefs.h"
#include "Sound/SoundCue.h"

using namespace MenuGenPins;
namespace QCPaths = QuickConsumablePaths;

namespace QuickConsumableDummiesDetail
{
using AssetGenDummy::Param;

// InventoryBag: FindItem matches the exact class when AnyDerivedClass is false.
UClass* MakeBag(UClass* ItemBase)
{
    TOptional<FAssetGenDummy> Dummy = FAssetGenDummy::LoadOrCreate(QCPaths::Bag, UObject::StaticClass());
    if (!Dummy) return nullptr;
    Dummy->EnsureFunction(TEXT("FindItem"),
        { Param(TEXT("ItemClass"), AssetGenDummy::ClassOf(ItemBase)), Param(TEXT("RequireUnslottable"), Bool()), Param(TEXT("AnyDerivedClass"), Bool()) },
        { Param(TEXT("FoundItem"), Object(ItemBase)) }, false);
    Dummy->EnsureFunction(TEXT("IsOverflowBag"), {}, { Param(TEXT("Result"), Bool()) }, true);
    return Dummy->Finish() ? Dummy->Class() : nullptr;
}

// The hand-made COMP_Inventory dummy gets the bags, the bag change dispatcher and the equipment
// check. It is never created here: COMP_HackerInventory is its child.
bool CompleteInventory(UClass* Bag)
{
    TOptional<FAssetGenDummy> Dummy = FAssetGenDummy::LoadOrCreate(QCPaths::Inventory, nullptr);
    if (!Dummy) return false;
    Dummy->EnsureVariable(TEXT("Bags"), Array(Object(Bag)));
    Dummy->EnsureDispatcher(TEXT("OnBagChanged"), { Param(TEXT("Bag"), Object(Bag)), Param(TEXT("SlotIndex"), Int()) });
    Dummy->EnsureFunction(TEXT("IsEquipmentDisabled"), {}, { Param(TEXT("Result"), Bool()) }, true);
    return Dummy->Finish();
}

UClass* MakeConsumable(UClass* ItemBase, UClass* Character)
{
    TOptional<FAssetGenDummy> Dummy = FAssetGenDummy::LoadOrCreate(QCPaths::Consumable, ItemBase);
    if (!Dummy) return nullptr;
    Dummy->EnsureVariable(TEXT("DisplayMeshMaterial"), Object(UMaterialInterface::StaticClass()));
    Dummy->EnsureFunction(TEXT("UseConsumable"), { Param(TEXT("Character"), Object(Character)) },
        { Param(TEXT("ConsumedItem"), Object(Dummy->Class())) }, false);
    Dummy->EnsureFunction(TEXT("GetDisplayMesh"), {}, { Param(TEXT("SkeletalMesh"), Object(USkeletalMesh::StaticClass())) }, true);
    return Dummy->Finish() ? Dummy->Class() : nullptr;
}

// The item classes the VR body picks in the sources' ItemClasses.
bool MakeItems(UClass* ItemBase, UClass* Character)
{
    using AssetGenDummy::MakeEmpty;
    UClass* Consumable = MakeConsumable(ItemBase, Character);
    UClass* DermalPatch = MakeEmpty(QCPaths::DermalPatch, Consumable);
    UClass* BatteryPack = MakeEmpty(QCPaths::BatteryPack, Consumable);
    return MakeEmpty(QCPaths::Medipatch, DermalPatch) != nullptr
        && MakeEmpty(QCPaths::ICadBattery, BatteryPack) != nullptr;
}

// An empty sound cue at the game's path, so the VR body can pick it. Kept when it exists.
bool MakeSoundStandIn(const TCHAR* Path)
{
    if (AssetGenAsset::Exists(Path))
    {
        UE_LOG(LogAssetGen, Display, TEXT("Kept existing %s"), Path);
        return true;
    }
    UPackage* Package = AssetGenAsset::NewPackage(Path);
    USoundCue* Cue = NewObject<USoundCue>(Package, *AssetGenAsset::NameOf(Path), RF_Public | RF_Standalone);
    return Cue != nullptr && AssetGenAsset::Save(Cue, {});
}

bool MakeSoundStandIns()
{
    for (const TCHAR* Path : QCPaths::UseSounds)
    {
        if (!MakeSoundStandIn(Path)) return false;
    }
    return true;
}
} // namespace QuickConsumableDummiesDetail

bool QuickConsumableDummies::Generate()
{
    using namespace QuickConsumableDummiesDetail;
    UClass* ItemBase = FQuickConsumableRefs::LoadClass(QCPaths::ItemBase);
    UClass* Character = FQuickConsumableRefs::LoadClass(QCPaths::Character);
    if (ItemBase == nullptr || Character == nullptr) return false;
    UClass* Bag = MakeBag(ItemBase);
    return Bag != nullptr && CompleteInventory(Bag) && MakeItems(ItemBase, Character) && MakeSoundStandIns();
}
