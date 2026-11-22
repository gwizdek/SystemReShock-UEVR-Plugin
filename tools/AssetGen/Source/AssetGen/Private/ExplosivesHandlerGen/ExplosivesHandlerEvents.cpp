#include "ExplosivesHandlerBuild.h"

#include "AssetGenLog.h"
#include "Components/ActorComponent.h"
#include "Engine/Blueprint.h"
#include "ExplosivesHandlerGraph.h"
#include "ExplosivesHandlerRefs.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "MenuGen/MenuGenBlueprint.h"

namespace N = ExplosivesHandlerNames;

namespace
{
// The event node for an override (ReceiveBeginPlay) or a custom event (FuseBeep).
UK2Node_Event* FindEvent(UEdGraph* Graph, FName Name)
{
    TArray<UK2Node_Event*> Events;
    Graph->GetNodesOfClass<UK2Node_Event>(Events);
    for (UK2Node_Event* Event : Events)
    {
        const UK2Node_CustomEvent* Custom = Cast<UK2Node_CustomEvent>(Event);
        const FName EventName = Custom != nullptr ? Custom->CustomFunctionName : Event->EventReference.GetMemberName();
        if (EventName == Name)
        {
            return Event;
        }
    }
    UE_LOG(LogAssetGen, Error, TEXT("Event graph has no event %s"), *Name.ToString());
    ++FExplosivesGraph::Errors;
    return nullptr;
}

// VRBodyRef = GetOwner() as _BP_VRBody. The VR body sets HandInteraction and HeldExplosiveMesh
// in its own BeginPlay, which runs after the components' BeginPlay.
void BuildBeginPlay(FExplosivesGraph& G, UEdGraph* Graph)
{
    UK2Node_Event* BeginPlay = FindEvent(Graph, TEXT("ReceiveBeginPlay"));
    UK2Node_CallFunction* Owner = G.Own(TEXT("GetOwner"));
    UK2Node_DynamicCast* AsBody = G.Cast(G.ReturnValue(Owner), G.Refs.VRBody, false);
    UK2Node_VariableSet* Store = G.Set(N::VRBodyRef, AsBody->GetCastResultPin());
    G.Then(BeginPlay, AsBody);
    G.Exec(AsBody->GetValidCastPin(), Store);
}

// The count check: when the held type runs out, also while armed, the hand lets go. The second
// branch reads the count only while the hand holds an explosive.
void BuildTick(FExplosivesGraph& G, UEdGraph* Graph)
{
    UK2Node_Event* Tick = FindEvent(Graph, TEXT("ReceiveTick"));
    UK2Node_IfThenElse* Holding = G.Branch(G.Out(G.Own(N::IsHoldingExplosive), N::Result));
    UK2Node_CallFunction* Count = G.On(G.Var(N::HeldExplosive), G.Refs.Explosive, TEXT("GetTotalConsumableItemCount"));
    UK2Node_CallFunction* IsZero = G.Library(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
    G.Link(G.Out(Count, N::Result), G.In(IsZero, TEXT("A")));
    G.SetDefault(IsZero, TEXT("B"), TEXT("0"));
    UK2Node_IfThenElse* RanOut = G.Branch(G.ReturnValue(IsZero));
    G.Then(Tick, Holding);
    G.Exec(Holding->GetThenPin(), RanOut);
    G.Exec(RanOut->GetThenPin(), G.Own(N::ReleaseHeldExplosive));
}

void BuildFuseBeep(FExplosivesGraph& G, UEdGraph* Graph)
{
    UK2Node_Event* FuseBeep = FindEvent(Graph, N::FuseBeep);
    G.Then(FuseBeep, ExplosivesHandlerBuild::SoundAtHeldMesh(G, G.Refs.BeepSound));
}

// The disarm animation's timer runs it when the animation ends; arming and the release run it to
// end the animation early. It clears the timer, so a disarm animation ended early does not run
// it a second time.
void BuildEndDisarmAnimation(FExplosivesGraph& G, UEdGraph* Graph)
{
    UK2Node_Event* EndDisarm = FindEvent(Graph, N::EndDisarmAnimation);
    UK2Node_CallFunction* Clear = G.Library(UKismetSystemLibrary::StaticClass(), TEXT("K2_ClearAndInvalidateTimerHandle"));
    G.Link(G.Var(N::DisarmAnimationTimer), G.In(Clear, TEXT("Handle")));
    UK2Node_VariableSet* Stop = G.Set(N::bHeldExplosiveDisarming, nullptr);
    G.SetDefault(Stop, N::bHeldExplosiveDisarming, TEXT("false"));
    G.Chain(EndDisarm, { Clear, Stop });
}
} // namespace

void ExplosivesHandlerBuild::BuildEventGraph(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs)
{
    UEdGraph* Graph = Blueprint.Blueprint()->UbergraphPages[0];
    FExplosivesGraph G(Graph, Refs);
    BuildBeginPlay(G, Graph);
    BuildTick(G, Graph);
    BuildFuseBeep(G, Graph);
    BuildEndDisarmAnimation(G, Graph);
}
