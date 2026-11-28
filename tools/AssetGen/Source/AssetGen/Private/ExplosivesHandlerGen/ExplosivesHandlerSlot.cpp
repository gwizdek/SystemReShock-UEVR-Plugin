#include "ExplosivesHandlerBuild.h"

#include "ExplosivesHandlerGraph.h"
#include "ExplosivesHandlerRefs.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"

namespace N = ExplosivesHandlerNames;
namespace Category = ExplosivesItemCategory;
using ExplosivesHandlerBuild::FunctionGraph;

namespace
{
// Result = IsValid(HeldExplosive)
void BuildIsHoldingExplosive(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::IsHoldingExplosive), Refs);
    UK2Node_FunctionResult* Return = G.Return();
    G.Then(G.Entry(), Return);
    G.Link(G.IsValid(G.Var(N::HeldExplosive)), G.In(Return, N::Result));
}

// A proximity mine manager gives HandheldProximityMine, any other explosive HandheldGrenade.
void BuildGetHeldExplosiveCategory(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::GetHeldExplosiveCategory), Refs);
    UK2Node_DynamicCast* AsMine = G.Cast(G.Var(N::HeldExplosive), Refs.MineManager, false);
    G.Then(G.Entry(), AsMine);
    G.Exec(AsMine->GetValidCastPin(), G.ReturnCategory(Category::HandheldProximityMine));
    G.Exec(AsMine->GetInvalidCastPin(), G.ReturnCategory(Category::HandheldGrenade));
}

// The hand is empty, not on an interaction source, the slot shows an explosive and the hand
// reaches the slot socket. The first branch keeps the second from reading through a reference
// that is not set yet.
void BuildCanTakeFromSlot(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::CanTakeFromSlot), Refs);
    UEdGraphPin* Hand = G.Var(N::HandInteraction);
    UEdGraphPin* Body = G.Var(N::VRBodyRef);
    UK2Node_IfThenElse* HasRefs = G.Branch(G.And(G.IsValid(Hand), G.IsValid(Body)));
    UK2Node_CallFunction* Reaching = G.On(Hand, Refs.Hand, TEXT("IsReachingSocket"));
    G.Link(G.Var(N::ExplosiveSlotSocketName), G.In(Reaching, TEXT("InTogglerName")));
    G.Link(G.Var(N::ExplosiveSlotReach), G.In(Reaching, TEXT("InRange")));
    UK2Node_CallFunction* Shown = G.On(Body, Refs.VRBody, TEXT("IsExplosiveSlotShown"));
    UK2Node_IfThenElse* CanTake = G.Branch(G.AllOf({
        G.IsCategory(G.Member(Hand, Refs.Hand, TEXT("HeldItemCategory")), Category::None),
        G.Not(G.Member(Hand, Refs.Hand, TEXT("IsChannelingInteractionSource"))),
        G.Not(G.Member(Hand, Refs.Hand, TEXT("IsSnappedToInteractionSource"))),
        G.Out(Shown, N::Result),
        G.Out(Reaching, TEXT("ReturnValue")) }));
    UK2Node_FunctionResult* No = G.ReturnBool(false);
    G.Then(G.Entry(), HasRefs);
    G.Exec(HasRefs->GetThenPin(), Reaching);
    G.Then(Reaching, CanTake);
    G.Exec(CanTake->GetThenPin(), G.ReturnBool(true));
    G.Exec(HasRefs->GetElsePin(), No);
    G.Exec(CanTake->GetElsePin(), No);
}

// Main hand: the game equips the slot explosive. The event takes the slot number, index + 1.
void BuildEquipThroughGame(FExplosivesGraph& G, UEdGraphPin* From, UEdGraphNode* Yes, UEdGraphNode* No)
{
    const FExplosivesRefs& Refs = G.Refs;
    UEdGraphPin* Body = G.Var(N::VRBodyRef);
    UK2Node_DynamicCast* AsImplant = G.Cast(G.Member(Body, Refs.VRBody, TEXT("HackerPawn")), Refs.Pawn, false);
    UK2Node_CallFunction* Equip = G.On(AsImplant->GetCastResultPin(), Refs.Pawn, TEXT("ReceiveInputForHotbarSlotByIndex"));
    UK2Node_CallFunction* SlotNumber = G.Library(UKismetMathLibrary::StaticClass(), TEXT("Add_IntInt"));
    G.Link(G.Member(Body, Refs.VRBody, TEXT("SlotExplosiveIndex")), G.In(SlotNumber, TEXT("A")));
    G.SetDefault(SlotNumber, TEXT("B"), TEXT("1"));
    G.Link(G.ReturnValue(SlotNumber), G.In(Equip, TEXT("SlotNumber")));
    G.SetDefault(Equip, TEXT("Activate"), TEXT("true"));
    G.Exec(From, AsImplant);
    G.Exec(AsImplant->GetValidCastPin(), Equip);
    G.Then(Equip, Yes);
    G.Exec(AsImplant->GetInvalidCastPin(), No);
}

// Offhand: the hand holds the slot explosive. Only a hand with a held mesh can.
void BuildTakeIntoOffhand(FExplosivesGraph& G, UEdGraphPin* From, UEdGraphNode* Yes, UEdGraphNode* No)
{
    UK2Node_IfThenElse* HasMesh = G.Branch(G.IsValid(G.Var(N::HeldExplosiveMesh)));
    UK2Node_CallFunction* Take = G.Own(N::TakeHeldExplosive);
    G.Link(G.Member(G.Var(N::VRBodyRef), G.Refs.VRBody, TEXT("SlotExplosive")), G.In(Take, N::Manager));
    G.Exec(From, HasMesh);
    G.Exec(HasMesh->GetThenPin(), Take);
    G.Then(Take, Yes);
    G.Exec(HasMesh->GetElsePin(), No);
}

void BuildTryTakeFromSlot(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::TryTakeFromSlot), Refs);
    UK2Node_CallFunction* CanTake = G.Own(N::CanTakeFromSlot);
    UK2Node_IfThenElse* Allowed = G.Branch(G.Out(CanTake, N::Result));
    UK2Node_IfThenElse* MainHand = G.Branch(G.Member(G.Var(N::HandInteraction), Refs.Hand, TEXT("bIsMainHand")));
    UK2Node_FunctionResult* No = G.ReturnBool(false);
    UK2Node_FunctionResult* Yes = G.ReturnBool(true);
    G.Chain(G.Entry(), { CanTake, Allowed });
    G.Exec(Allowed->GetElsePin(), No);
    G.Exec(Allowed->GetThenPin(), MainHand);
    BuildEquipThroughGame(G, MainHand->GetThenPin(), Yes, No);
    BuildTakeIntoOffhand(G, MainHand->GetElsePin(), Yes, No);
}

void BuildTakeHeldExplosive(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::TakeHeldExplosive), Refs);
    UK2Node_VariableSet* Store = G.Set(N::HeldExplosive, G.Input(N::Manager));
    UK2Node_CallFunction* SetCategory = G.On(G.Var(N::HandInteraction), Refs.Hand, TEXT("SetHeldItemCategory"));
    G.Link(G.Out(G.Own(N::GetHeldExplosiveCategory), N::Result), G.In(SetCategory, TEXT("ItemCategory")));
    UK2Node_CallFunction* Show = G.Own(N::ShowHeldExplosiveMesh);
    UK2Node_CallFunction* Update = G.On(G.Var(N::VRBodyRef), Refs.VRBody, TEXT("UpdateExplosiveSlot"));
    G.Chain(G.Entry(), { Store, SetCategory, Show, Update });
}
} // namespace

void ExplosivesHandlerBuild::BuildSlotFunctions(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs)
{
    BuildIsHoldingExplosive(Blueprint, Refs);
    BuildGetHeldExplosiveCategory(Blueprint, Refs);
    BuildCanTakeFromSlot(Blueprint, Refs);
    BuildTryTakeFromSlot(Blueprint, Refs);
    BuildTakeHeldExplosive(Blueprint, Refs);
}
