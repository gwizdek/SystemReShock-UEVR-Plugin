#include "QuickConsumableDummies.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGenLog.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Materials/MaterialInterface.h"
#include "MenuGen/MenuGenBlueprint.h"
#include "MenuGen/MenuGenTypes.h"
#include "QuickConsumableRefs.h"
#include "Sound/SoundCue.h"

using namespace MenuGenPins;
namespace QCPaths = QuickConsumablePaths;

namespace QuickConsumableDummiesDetail
{
// One dummy Blueprint being completed. bChanged says whether it must be compiled and saved.
struct FDummy
{
    TSharedPtr<FMenuGenBlueprint> BP;
    bool bChanged = false;

    UClass* Class() const { return BP->Class(); }
    UBlueprint* Blueprint() const { return BP->Blueprint(); }
};

FMenuGenParam DummyParam(const TCHAR* Name, const FEdGraphPinType& Type)
{
    return FMenuGenParam{ FName(Name), Type };
}

FEdGraphPinType ClassOf(UClass* MetaClass)
{
    FEdGraphPinType Type = Simple(UEdGraphSchema_K2::PC_Class);
    Type.PinSubCategoryObject = MetaClass;
    return Type;
}

TOptional<FDummy> LoadOrCreate(const TCHAR* Path, UClass* Parent)
{
    FDummy Dummy;
    if (AssetGenAsset::Exists(Path))
    {
        Dummy.BP = FMenuGenBlueprint::Load(Path);
    }
    else if (Parent != nullptr)
    {
        Dummy.BP = FMenuGenBlueprint::Create(Path, Parent, false);
        Dummy.bChanged = true;
    }
    if (!Dummy.BP.IsValid())
    {
        return {};
    }
    return Dummy;
}

bool HasFunctionGraph(UBlueprint* Blueprint, FName Name)
{
    return Blueprint->FunctionGraphs.ContainsByPredicate([Name](UEdGraph* Graph) { return Graph->GetFName() == Name; });
}

void EnsureVariable(FDummy& Dummy, const TCHAR* Name, const FEdGraphPinType& Type)
{
    if (FBlueprintEditorUtils::FindNewVariableIndex(Dummy.Blueprint(), Name) != INDEX_NONE) return;
    Dummy.BP->AddVariable(Name, Type);
    Dummy.bChanged = true;
}

void EnsureDispatcher(FDummy& Dummy, const TCHAR* Name, const TArray<FMenuGenParam>& Params)
{
    if (FBlueprintEditorUtils::FindNewVariableIndex(Dummy.Blueprint(), Name) != INDEX_NONE) return;
    Dummy.BP->AddDispatcher(Name, Params);
    Dummy.bChanged = true;
}

void EnsureFunction(FDummy& Dummy, const TCHAR* Name, const TArray<FMenuGenParam>& Inputs, const TArray<FMenuGenParam>& Outputs, bool bPure)
{
    if (HasFunctionGraph(Dummy.Blueprint(), Name)) return;
    Dummy.BP->AddFunction(Name, Inputs, Outputs, bPure);
    Dummy.bChanged = true;
}

bool Finish(FDummy& Dummy)
{
    if (!Dummy.bChanged)
    {
        UE_LOG(LogAssetGen, Display, TEXT("%s has every member"), *Dummy.Blueprint()->GetName());
        return true;
    }
    return Dummy.BP->Compile(TEXT("dummy")) && Dummy.BP->Save({});
}

// InventoryBag: FindItem matches the exact class when AnyDerivedClass is false.
UClass* MakeBag(UClass* ItemBase)
{
    TOptional<FDummy> Dummy = LoadOrCreate(QCPaths::Bag, UObject::StaticClass());
    if (!Dummy) return nullptr;
    EnsureFunction(*Dummy, TEXT("FindItem"),
        { DummyParam(TEXT("ItemClass"), ClassOf(ItemBase)), DummyParam(TEXT("RequireUnslottable"), Bool()), DummyParam(TEXT("AnyDerivedClass"), Bool()) },
        { DummyParam(TEXT("FoundItem"), Object(ItemBase)) }, false);
    EnsureFunction(*Dummy, TEXT("IsOverflowBag"), {}, { DummyParam(TEXT("Result"), Bool()) }, true);
    return Finish(*Dummy) ? Dummy->Class() : nullptr;
}

// The hand-made COMP_Inventory dummy gets the bags, the bag change dispatcher and the equipment
// check. It is never created here: COMP_HackerInventory is its child.
bool CompleteInventory(UClass* Bag)
{
    TOptional<FDummy> Dummy = LoadOrCreate(QCPaths::Inventory, nullptr);
    if (!Dummy) return false;
    EnsureVariable(*Dummy, TEXT("Bags"), Array(Object(Bag)));
    EnsureDispatcher(*Dummy, TEXT("OnBagChanged"), { DummyParam(TEXT("Bag"), Object(Bag)), DummyParam(TEXT("SlotIndex"), Int()) });
    EnsureFunction(*Dummy, TEXT("IsEquipmentDisabled"), {}, { DummyParam(TEXT("Result"), Bool()) }, true);
    return Finish(*Dummy);
}

UClass* MakeConsumable(UClass* ItemBase, UClass* Character)
{
    TOptional<FDummy> Dummy = LoadOrCreate(QCPaths::Consumable, ItemBase);
    if (!Dummy) return nullptr;
    EnsureVariable(*Dummy, TEXT("DisplayMeshMaterial"), Object(UMaterialInterface::StaticClass()));
    EnsureFunction(*Dummy, TEXT("UseConsumable"), { DummyParam(TEXT("Character"), Object(Character)) },
        { DummyParam(TEXT("ConsumedItem"), Object(Dummy->Class())) }, false);
    EnsureFunction(*Dummy, TEXT("GetDisplayMesh"), {}, { DummyParam(TEXT("SkeletalMesh"), Object(USkeletalMesh::StaticClass())) }, true);
    return Finish(*Dummy) ? Dummy->Class() : nullptr;
}

// An item class with no members of its own. The VR body picks it in the sources' ItemClasses.
UClass* MakeEmpty(const TCHAR* Path, UClass* Parent)
{
    if (Parent == nullptr) return nullptr;
    TOptional<FDummy> Dummy = LoadOrCreate(Path, Parent);
    if (!Dummy) return nullptr;
    return Finish(*Dummy) ? Dummy->Class() : nullptr;
}

bool MakeItems(UClass* ItemBase, UClass* Character)
{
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
