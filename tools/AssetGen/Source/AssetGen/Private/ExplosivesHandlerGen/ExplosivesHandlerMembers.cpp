#include "ExplosivesHandlerBuild.h"

#include "AssetGenLog.h"
#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/EngineTypes.h"
#include "ExplosivesHandlerRefs.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "MenuGen/MenuGenBlueprint.h"
#include "MenuGen/MenuGenGraph.h"
#include "MenuGen/MenuGenTypes.h"

using namespace MenuGenPins;
namespace N = ExplosivesHandlerNames;

namespace
{
FEdGraphPinType StructType(UScriptStruct* Struct)
{
    FEdGraphPinType Type = Simple(UEdGraphSchema_K2::PC_Struct);
    Type.PinSubCategoryObject = Struct;
    return Type;
}

FMenuGenParam Param(FName Name, const FEdGraphPinType& Type)
{
    return FMenuGenParam{ Name, Type };
}

// A transform default is "location|pitch,yaw,roll|scale". The two offsets are relative to
// LeftHandItemSocket and are the mirror images of the right hand's offsets from the anim BPs'
// GetDefaultParams (at RightHandGunSocket), mirrored as the ArmAnimation generator mirrors the
// hands, with the object's own X axis flipped (see the plan). The grenade's right offset is
// location (-1.7, -1, -2.8), rotation X 1.1, Y -10, Z 0. The mine's offset was tuned by eye here,
// in the left hand; the right one, (2.43, -0.80, -1.06), rotation X 101.62, Y 44.79, Z -4.32, is
// its mirror. The ArmAnimation generator logs the mirror of both right offsets.
void AddVariables(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    const FEdGraphPinType Transform = StructType(TBaseStructure<FTransform>::Get());
    BP.AddVariable(N::VRBodyRef, Object(Refs.VRBody));
    BP.AddVariable(N::HandInteraction, Object(Refs.Hand));
    BP.AddVariable(N::HeldExplosive, Object(Refs.Explosive));
    BP.AddVariable(N::bHeldExplosiveArmed, Bool(), false, TEXT("false"));
    BP.AddVariable(N::bHeldExplosiveDisarming, Bool(), false, TEXT("false"));
    BP.AddVariable(N::DisarmAnimationTimer, StructType(FTimerHandle::StaticStruct()));
    BP.AddVariable(N::HeldExplosiveMesh, Object(USkeletalMeshComponent::StaticClass()));
    BP.AddVariable(N::ExplosiveSlotSocketName, Name(), false, TEXT("ExplosiveSlotSocket"));
    BP.AddVariable(N::ExplosiveSlotReach, Float(), false, TEXT("10.0"));
    BP.AddVariable(N::FuseBeepTimer, StructType(FTimerHandle::StaticStruct()));
    BP.AddVariable(N::HeldGrenadeOffset, Transform, false, TEXT("-1.36,-0.37,1.38|0,-170,91.1|1,1,1"));
    BP.AddVariable(N::HeldMineOffset, Transform, false, TEXT("2.77,-2.11,1.18|-3.06,135.13,-165.34|1,1,1"));
}

void AddFunctions(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    const TArray<FMenuGenParam> NoParams;
    const TArray<FMenuGenParam> BoolResult = { Param(N::Result, Bool()) };
    BP.AddFunction(N::IsHoldingExplosive, NoParams, BoolResult, true);
    BP.AddFunction(N::GetHeldExplosiveCategory, NoParams, { Param(N::Result, Byte(Refs.Category)) }, true);
    BP.AddFunction(N::CanTakeFromSlot, NoParams, BoolResult, false);
    BP.AddFunction(N::TryTakeFromSlot, NoParams, BoolResult, false);
    BP.AddFunction(N::TakeHeldExplosive, { Param(N::Manager, Object(Refs.Explosive)) }, NoParams, false);
    BP.AddFunction(N::ShowHeldExplosiveMesh, NoParams, NoParams, false);
    BP.AddFunction(N::ReleaseHeldExplosive, NoParams, NoParams, false);
    BP.AddFunction(N::TryReturnToBackpack, NoParams, BoolResult, false);
    BP.AddFunction(N::SetHeldExplosiveArmed, { Param(N::bArmed, Bool()) }, NoParams, false);
}

// The editor puts disabled BeginPlay and Tick nodes into a new component's event graph. They are
// replaced by real ones, together with the events that SetHeldExplosiveArmed's timers run:
// FuseBeep and EndDisarmAnimation.
void AddEvents(FMenuGenBlueprint& BP)
{
    UEdGraph* EventGraph = BP.Blueprint()->UbergraphPages[0];
    TArray<UK2Node_Event*> Defaults;
    EventGraph->GetNodesOfClass<UK2Node_Event>(Defaults);
    for (UK2Node_Event* Node : Defaults)
    {
        EventGraph->RemoveNode(Node);
    }
    FMenuGenGraph G(EventGraph);
    for (const TCHAR* Event : { TEXT("ReceiveBeginPlay"), TEXT("ReceiveTick") })
    {
        G.Make<UK2Node_Event>([Event](UK2Node_Event* Node)
        {
            Node->EventReference.SetExternalMember(Event, UActorComponent::StaticClass());
            Node->bOverrideFunction = true;
        });
    }
    for (const TCHAR* Event : { N::FuseBeep, N::EndDisarmAnimation })
    {
        G.Make<UK2Node_CustomEvent>([Event](UK2Node_CustomEvent* Node)
        {
            Node->CustomFunctionName = Event;
            Node->bIsEditable = true;
        });
    }
}
} // namespace

void ExplosivesHandlerBuild::AddMembers(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs)
{
    AddVariables(Blueprint, Refs);
    AddFunctions(Blueprint, Refs);
    AddEvents(Blueprint);
}

UEdGraph* ExplosivesHandlerBuild::FunctionGraph(FMenuGenBlueprint& Blueprint, FName Name)
{
    for (UEdGraph* Graph : Blueprint.Blueprint()->FunctionGraphs)
    {
        if (Graph->GetFName() == Name)
        {
            return Graph;
        }
    }
    UE_LOG(LogAssetGen, Error, TEXT("%s has no function graph %s"), *Blueprint.Blueprint()->GetName(), *Name.ToString());
    return nullptr;
}
