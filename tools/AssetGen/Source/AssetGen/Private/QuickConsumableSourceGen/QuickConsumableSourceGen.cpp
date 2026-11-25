#include "QuickConsumableSourceGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGenLog.h"
#include "Engine/Blueprint.h"
#include "ExplosivesHandlerGen/ExplosivesHandlerGraph.h"
#include "ExplosivesHandlerGen/ExplosivesHandlerLayout.h"
#include "MenuGen/MenuGenBlueprint.h"
#include "QuickConsumableBuild.h"
#include "QuickConsumableDummies.h"
#include "QuickConsumableRefs.h"

namespace QuickConsumableSourceGenDetail
{
void ArrangeFunctionGraphs(UBlueprint* Blueprint)
{
    for (UEdGraph* Graph : Blueprint->FunctionGraphs)
    {
        ExplosivesHandlerLayout::Arrange(Graph);
    }
}

// The bodies call the component's own functions, so the members are compiled first and the
// bodies are built on the compiled class.
bool Build(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs)
{
    QuickConsumableBuild::AddMembers(Blueprint, Refs);
    if (!Blueprint.Compile(TEXT("members")))
    {
        return false;
    }
    QuickConsumableBuild::BuildStackFunctions(Blueprint, Refs);
    QuickConsumableBuild::BuildSlotFunctions(Blueprint, Refs);
    ArrangeFunctionGraphs(Blueprint.Blueprint());
    if (FExplosivesGraph::Errors > 0)
    {
        UE_LOG(LogAssetGen, Error, TEXT("%d nodes or links of the quick consumable source failed."), FExplosivesGraph::Errors);
        return false;
    }
    return Blueprint.Compile(TEXT("graphs"));
}
} // namespace QuickConsumableSourceGenDetail

bool QuickConsumableSourceGen::Generate(const FAssetGenContext& Context)
{
    if (!QuickConsumableDummies::Generate())
    {
        return false;
    }
    const FString PackagePath = QuickConsumablePaths::Source;
    if (AssetGenAsset::Exists(PackagePath) && !Context.bOverwrite)
    {
        UE_LOG(LogAssetGen, Display, TEXT("Kept existing %s"), *PackagePath);
        return true;
    }
    FQuickConsumableRefs Refs;
    if (!Refs.Load())
    {
        return false;
    }
    TSharedPtr<FMenuGenBlueprint> Blueprint = FMenuGenBlueprint::Create(PackagePath, Refs.Parent, false);
    if (!Blueprint.IsValid())
    {
        return false;
    }
    FExplosivesGraph::Errors = 0;
    if (!QuickConsumableSourceGenDetail::Build(*Blueprint, Refs))
    {
        return false;
    }
    return Blueprint->Save({ AssetGen::ModChunk });
}
