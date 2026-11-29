#include "HeadlampDummiesGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGen/AssetGenDummy.h"
#include "AssetGenLog.h"
#include "Engine/StaticMesh.h"
#include "MenuGen/MenuGenTypes.h"

namespace HeadlampDummiesDetail
{
constexpr const TCHAR* ItemBasePath = TEXT("/Game/Blueprints/Inventory/ITEM_Base");
constexpr const TCHAR* InventoryPath = TEXT("/Game/Blueprints/Inventory/COMP_Inventory");
constexpr const TCHAR* UpgradeBasePath = TEXT("/Game/Blueprints/Inventory/ITEM_UpgradeBase");
constexpr const TCHAR* HardwareBasePath = TEXT("/Game/Blueprints/Inventory/Items/Hardware/ITEM_HardwareBase");
constexpr const TCHAR* VisionUnitBasePath = TEXT("/Game/Blueprints/Inventory/Items/Hardware/HARDWARE_VisionUnit_Base");
constexpr const TCHAR* HeadLampPath = TEXT("/Game/Blueprints/Inventory/Items/Hardware/HARDWARE_HeadLamp");
constexpr const TCHAR* LanternMeshPath = TEXT("/Game/Art/Interactables/Pickups/Hardware/HeadLantern/Meshes/SM_HeadLantern");

constexpr const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
// The engine's cylinder is 1 m high; the stand-in is about the size of a hand lamp.
constexpr float LanternStandInScale = 0.1f;

// COMP_Inventory.FindItem searches every bag; it matches the exact class when AnyDerivedClass
// is false.
bool CompleteInventory(UClass* ItemBase)
{
    using namespace MenuGenPins;
    using AssetGenDummy::Param;
    TOptional<FAssetGenDummy> Dummy = FAssetGenDummy::LoadOrCreate(InventoryPath, nullptr);
    if (!Dummy) return false;
    Dummy->EnsureFunction(TEXT("FindItem"),
        { Param(TEXT("ItemClass"), AssetGenDummy::ClassOf(ItemBase)), Param(TEXT("RequireUnslottable"), Bool()), Param(TEXT("AnyDerivedClass"), Bool()) },
        { Param(TEXT("FoundItem"), Object(ItemBase)) }, false);
    return Dummy->Finish();
}

// The game's chain: ITEM_Base, ITEM_UpgradeBase, ITEM_HardwareBase, HARDWARE_VisionUnit_Base,
// HARDWARE_HeadLamp. Both vision unit versions (the headlamp and the infrared unit) are children
// of HARDWARE_VisionUnit_Base, which UpdateHeadlamp looks for.
bool MakeHardware(UClass* ItemBase)
{
    using AssetGenDummy::MakeEmpty;
    UClass* Upgrade = MakeEmpty(UpgradeBasePath, ItemBase);
    UClass* Hardware = MakeEmpty(HardwareBasePath, Upgrade);
    UClass* VisionUnit = MakeEmpty(VisionUnitBasePath, Hardware);
    return MakeEmpty(HeadLampPath, VisionUnit) != nullptr;
}

bool MakeLanternStandIn(bool bOverwrite)
{
    const FString Path = LanternMeshPath;
    if (AssetGenAsset::Exists(Path) && !bOverwrite) return AssetGenAsset::LoadExisting<UStaticMesh>(Path) != nullptr;
    UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, CylinderPath);
    if (Cylinder == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load %s"), CylinderPath);
        return false;
    }
    UPackage* Package = AssetGenAsset::NewPackage(Path);
    const FString Name = AssetGenAsset::NameOf(Path);
    AssetGenAsset::Evict(Package, Name);
    UStaticMesh* Mesh = DuplicateObject<UStaticMesh>(Cylinder, Package, *Name);
    Mesh->SetFlags(RF_Public | RF_Standalone);
    Mesh->GetSourceModel(0).BuildSettings.BuildScale3D = FVector(LanternStandInScale);
    Mesh->Build(true);
    UE_LOG(LogAssetGen, Display, TEXT("Made %s"), *Path);
    return AssetGenAsset::Save(Mesh, {});
}
} // namespace HeadlampDummiesDetail

bool HeadlampDummiesGen::Generate(const FAssetGenContext& Context)
{
    using namespace HeadlampDummiesDetail;
    UClass* ItemBase = AssetGenDummy::LoadClass(ItemBasePath);
    return ItemBase != nullptr && CompleteInventory(ItemBase) && MakeHardware(ItemBase) && MakeLanternStandIn(Context.bOverwrite);
}
