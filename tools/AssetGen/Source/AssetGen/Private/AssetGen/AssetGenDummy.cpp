#include "AssetGenDummy.h"

#include "AssetGenAsset.h"
#include "AssetGenLog.h"
#include "Engine/Blueprint.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "MenuGen/MenuGenBlueprint.h"

namespace AssetGenDummyDetail
{
bool HasFunctionGraph(UBlueprint* Blueprint, FName Name)
{
    return Blueprint->FunctionGraphs.ContainsByPredicate([Name](UEdGraph* Graph) { return Graph->GetFName() == Name; });
}

bool HasVariable(UBlueprint* Blueprint, const TCHAR* Name)
{
    return FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, Name) != INDEX_NONE;
}
} // namespace AssetGenDummyDetail

UClass* FAssetGenDummy::Class() const
{
    return BP->Class();
}

UBlueprint* FAssetGenDummy::Blueprint() const
{
    return BP->Blueprint();
}

TOptional<FAssetGenDummy> FAssetGenDummy::LoadOrCreate(const TCHAR* Path, UClass* Parent)
{
    FAssetGenDummy Dummy;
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
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load or create the dummy %s"), Path);
        return {};
    }
    return Dummy;
}

void FAssetGenDummy::EnsureVariable(const TCHAR* Name, const FEdGraphPinType& Type)
{
    if (AssetGenDummyDetail::HasVariable(Blueprint(), Name)) return;
    BP->AddVariable(Name, Type);
    bChanged = true;
}

void FAssetGenDummy::EnsureDispatcher(const TCHAR* Name, const TArray<FMenuGenParam>& Params)
{
    if (AssetGenDummyDetail::HasVariable(Blueprint(), Name)) return;
    BP->AddDispatcher(Name, Params);
    bChanged = true;
}

void FAssetGenDummy::EnsureFunction(const TCHAR* Name, const TArray<FMenuGenParam>& Inputs, const TArray<FMenuGenParam>& Outputs, bool bPure)
{
    if (AssetGenDummyDetail::HasFunctionGraph(Blueprint(), Name)) return;
    BP->AddFunction(Name, Inputs, Outputs, bPure);
    bChanged = true;
}

bool FAssetGenDummy::Finish()
{
    if (!bChanged)
    {
        UE_LOG(LogAssetGen, Display, TEXT("%s has every member"), *Blueprint()->GetName());
        return true;
    }
    return BP->Compile(TEXT("dummy")) && BP->Save({});
}

FMenuGenParam AssetGenDummy::Param(const TCHAR* Name, const FEdGraphPinType& Type)
{
    return FMenuGenParam{ FName(Name), Type };
}

UClass* AssetGenDummy::LoadClass(const TCHAR* PackagePath)
{
    const FString ClassPath = AssetGenAsset::ObjectPath(PackagePath) + TEXT("_C");
    UClass* Class = LoadObject<UClass>(nullptr, *ClassPath);
    if (Class == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load class %s"), *ClassPath);
    }
    return Class;
}

FEdGraphPinType AssetGenDummy::ClassOf(UClass* MetaClass)
{
    FEdGraphPinType Type = MenuGenPins::Simple(UEdGraphSchema_K2::PC_Class);
    Type.PinSubCategoryObject = MetaClass;
    return Type;
}

UClass* AssetGenDummy::MakeEmpty(const TCHAR* Path, UClass* Parent)
{
    if (Parent == nullptr) return nullptr;
    TOptional<FAssetGenDummy> Dummy = FAssetGenDummy::LoadOrCreate(Path, Parent);
    if (!Dummy) return nullptr;
    return Dummy->Finish() ? Dummy->Class() : nullptr;
}
