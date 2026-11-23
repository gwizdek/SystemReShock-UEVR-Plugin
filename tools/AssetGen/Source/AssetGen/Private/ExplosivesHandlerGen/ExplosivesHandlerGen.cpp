#include "ExplosivesHandlerGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGenLog.h"
#include "Components/SceneComponent.h"
#include "Engine/Blueprint.h"
#include "ExplosivesHandlerBuild.h"
#include "ExplosivesHandlerGraph.h"
#include "ExplosivesHandlerLayout.h"
#include "ExplosivesHandlerRefs.h"
#include "MenuGen/MenuGenBlueprint.h"

namespace
{
void ArrangeGraphs(UBlueprint* Blueprint)
{
    for (UEdGraph* Graph : Blueprint->FunctionGraphs)
    {
        ExplosivesHandlerLayout::Arrange(Graph);
    }
    for (UEdGraph* Graph : Blueprint->UbergraphPages)
    {
        ExplosivesHandlerLayout::Arrange(Graph);
    }
}

// The bodies call the component's own functions and read its variables, so the members are
// compiled first and the bodies are built on the compiled class.
bool Build(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs)
{
    ExplosivesHandlerBuild::AddMembers(Blueprint, Refs);
    if (!Blueprint.Compile(TEXT("members")))
    {
        return false;
    }
    ExplosivesHandlerBuild::BuildSlotFunctions(Blueprint, Refs);
    ExplosivesHandlerBuild::BuildHeldFunctions(Blueprint, Refs);
    ExplosivesHandlerBuild::BuildEventGraph(Blueprint, Refs);
    ArrangeGraphs(Blueprint.Blueprint());
    if (FExplosivesGraph::Errors > 0)
    {
        UE_LOG(LogAssetGen, Error, TEXT("%d nodes or links of the explosives handler failed."), FExplosivesGraph::Errors);
        return false;
    }
    return Blueprint.Compile(TEXT("graphs"));
}
} // namespace

bool ExplosivesHandlerGen::Generate(const FAssetGenContext& Context)
{
    const FString PackagePath = ExplosivesHandlerPaths::Handler;
    if (AssetGenAsset::Exists(PackagePath) && !Context.bOverwrite)
    {
        UE_LOG(LogAssetGen, Display, TEXT("Kept existing %s"), *PackagePath);
        return true;
    }
    FExplosivesRefs Refs;
    if (!Refs.Load())
    {
        return false;
    }
    TSharedPtr<FMenuGenBlueprint> Blueprint = FMenuGenBlueprint::Create(PackagePath, USceneComponent::StaticClass(), false);
    if (!Blueprint.IsValid())
    {
        return false;
    }
    FExplosivesGraph::Errors = 0;
    if (!Build(*Blueprint, Refs))
    {
        return false;
    }
    return Blueprint->Save({ AssetGen::ModChunk });
}
