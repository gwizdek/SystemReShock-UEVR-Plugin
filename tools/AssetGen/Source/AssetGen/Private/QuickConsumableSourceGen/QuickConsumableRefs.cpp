#include "QuickConsumableRefs.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGenLog.h"
#include "Engine/Blueprint.h"

namespace QuickConsumableRefsDetail
{
UEdGraph* FindMacro(const TCHAR* LibraryPath, FName Name)
{
    UBlueprint* Library = LoadObject<UBlueprint>(nullptr, LibraryPath);
    if (Library != nullptr)
    {
        for (UEdGraph* Graph : Library->MacroGraphs)
        {
            if (Graph->GetFName() == Name)
            {
                return Graph;
            }
        }
    }
    UE_LOG(LogAssetGen, Error, TEXT("Cannot find macro %s in %s"), *Name.ToString(), LibraryPath);
    return nullptr;
}
} // namespace QuickConsumableRefsDetail

UClass* FQuickConsumableRefs::LoadClass(const TCHAR* PackagePath)
{
    const FString ClassPath = AssetGenAsset::ObjectPath(PackagePath) + TEXT("_C");
    UClass* Class = LoadObject<UClass>(nullptr, *ClassPath);
    if (Class == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load class %s"), *ClassPath);
    }
    return Class;
}

bool FQuickConsumableRefs::Load()
{
    Parent = LoadClass(QuickConsumablePaths::Parent);
    Hand = LoadClass(QuickConsumablePaths::Hand);
    Character = LoadClass(QuickConsumablePaths::Character);
    HackerPawn = LoadClass(QuickConsumablePaths::HackerPawn);
    Inventory = LoadClass(QuickConsumablePaths::Inventory);
    Bag = LoadClass(QuickConsumablePaths::Bag);
    Consumable = LoadClass(QuickConsumablePaths::Consumable);
    ForEachLoop = QuickConsumableRefsDetail::FindMacro(QuickConsumablePaths::StandardMacros, TEXT("ForEachLoop"));
    ForLoop = QuickConsumableRefsDetail::FindMacro(QuickConsumablePaths::StandardMacros, TEXT("ForLoop"));
    return Parent && Hand && Character && HackerPawn && Inventory && Bag && Consumable && ForEachLoop && ForLoop;
}
