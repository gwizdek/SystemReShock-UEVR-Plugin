#include "QuickConsumableBuild.h"

#include "EdGraphSchema_K2.h"
#include "ExplosivesHandlerGen/ExplosivesHandlerGraph.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "Kismet/GameplayStatics.h"
#include "MenuGen/MenuGenBlueprint.h"
#include "QuickConsumableRefs.h"

namespace QCN = QuickConsumableNames;
using QuickConsumableBuild::PinOf;

namespace QuickConsumableStackDetail
{
// The hacker's inventory, or None when Character is not the hacker.
void BuildGetInventory(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_DynamicCast* Hacker = G.Cast(G.Input(QCN::Character), Refs.HackerPawn, false);
    G.Then(G.Entry(), Hacker);
    UK2Node_FunctionResult* Found = G.Return();
    G.Link(G.Member(Hacker->GetCastResultPin(), Refs.HackerPawn, TEXT("COMP_HackerInventory")), G.In(Found, QCN::Inventory));
    G.Exec(Hacker->GetValidCastPin(), Found);
    G.Exec(Hacker->GetInvalidCastPin(), G.Return());
}

// The first stack of exactly ItemClass in a bag that is not the overflow bag.
void BuildFindStackOfClass(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_MacroInstance* Loop = QuickConsumableBuild::ForEach(G, Refs, G.Member(G.Input(QCN::Inventory), Refs.Inventory, TEXT("Bags")));
    G.Link(G.Out(G.Entry(), UEdGraphSchema_K2::PN_Then), QuickConsumableBuild::ExecIn(Loop));
    UEdGraphPin* Bag = PinOf(Loop, TEXT("Array Element"));
    UK2Node_IfThenElse* Valid = G.Branch(G.IsValid(Bag));
    G.Exec(PinOf(Loop, TEXT("LoopBody")), Valid);
    UK2Node_IfThenElse* Overflow = G.Branch(G.Out(G.On(Bag, Refs.Bag, TEXT("IsOverflowBag")), QCN::Result));
    G.Exec(Valid->GetThenPin(), Overflow);

    UK2Node_CallFunction* Find = G.On(Bag, Refs.Bag, TEXT("FindItem"));
    G.Link(G.Input(QCN::ItemClass), G.In(Find, TEXT("ItemClass")));
    G.SetDefault(Find, TEXT("RequireUnslottable"), TEXT("false"));
    G.SetDefault(Find, TEXT("AnyDerivedClass"), TEXT("false"));
    G.Exec(Overflow->GetElsePin(), Find);
    UK2Node_DynamicCast* Stack = G.Cast(G.Out(Find, TEXT("FoundItem")), Refs.Consumable, true);
    UK2Node_IfThenElse* Found = G.Branch(Stack->GetBoolSuccessPin());
    G.Then(Find, Found);

    UK2Node_FunctionResult* Return = G.Return();
    G.Link(Stack->GetCastResultPin(), G.In(Return, QCN::Stack));
    G.Exec(Found->GetThenPin(), Return);
    G.Exec(PinOf(Loop, TEXT("Completed")), G.Return());
}

// The first stack of the classes in ItemClasses, in their order.
void BuildFindStack(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_MacroInstance* Loop = QuickConsumableBuild::ForEach(G, Refs, G.Var(QCN::ItemClasses));
    G.Link(G.Out(G.Entry(), UEdGraphSchema_K2::PN_Then), QuickConsumableBuild::ExecIn(Loop));
    UK2Node_CallFunction* Find = G.Own(QCN::FindStackOfClass);
    G.Link(G.Input(QCN::Inventory), G.In(Find, QCN::Inventory));
    G.Link(PinOf(Loop, TEXT("Array Element")), G.In(Find, QCN::ItemClass));
    G.Exec(PinOf(Loop, TEXT("LoopBody")), Find);
    UK2Node_IfThenElse* Found = G.Branch(G.IsValid(G.Out(Find, QCN::Stack)));
    G.Then(Find, Found);

    UK2Node_FunctionResult* Return = G.Return();
    G.Link(G.Out(Find, QCN::Stack), G.In(Return, QCN::Stack));
    G.Exec(Found->GetThenPin(), Return);
    G.Exec(PinOf(Loop, TEXT("Completed")), G.Return());
}

// True when the hacker has a stack and the game has not disabled the equipment. The plugin
// checks full health or energy itself.
void BuildCanUse(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_CallFunction* Get = G.Own(QCN::GetInventory);
    G.Link(G.Input(QCN::Character), G.In(Get, QCN::Character));
    G.Then(G.Entry(), Get);
    UEdGraphPin* Inventory = G.Out(Get, QCN::Inventory);
    UK2Node_IfThenElse* Valid = G.Branch(G.IsValid(Inventory));
    G.Then(Get, Valid);
    G.Exec(Valid->GetElsePin(), G.ReturnBool(false));

    UK2Node_CallFunction* Find = G.Own(QCN::FindStack);
    G.Link(Inventory, G.In(Find, QCN::Inventory));
    G.Exec(Valid->GetThenPin(), Find);
    UEdGraphPin* Disabled = G.Out(G.On(Inventory, Refs.Inventory, TEXT("IsEquipmentDisabled")), QCN::Result);
    UK2Node_FunctionResult* Return = G.Return();
    G.Link(G.And(G.Not(Disabled), G.IsValid(G.Out(Find, QCN::Stack))), G.In(Return, QCN::Result));
    G.Then(Find, Return);
}

// Each of UseSounds, attached to the slot mesh, as the game's use montage plays them at the hand.
UK2Node_MacroInstance* PlayUseSounds(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_MacroInstance* Loop = QuickConsumableBuild::ForEach(G, Refs, G.Var(QCN::UseSounds));
    UK2Node_CallFunction* Spawn = G.Library(UGameplayStatics::StaticClass(), TEXT("SpawnSoundAttached"));
    G.Link(PinOf(Loop, TEXT("Array Element")), G.In(Spawn, TEXT("Sound")));
    G.Link(G.Var(QCN::SlotMesh), G.In(Spawn, TEXT("AttachToComponent")));
    G.Exec(PinOf(Loop, TEXT("LoopBody")), Spawn);
    return Loop;
}

// CanUse, then the stack's own UseConsumable (the effect and one item out of the bag), then the
// use sounds.
void BuildTryUse(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_CallFunction* Can = G.Own(QCN::CanUse);
    G.Link(G.Input(QCN::Character), G.In(Can, QCN::Character));
    G.Then(G.Entry(), Can);
    UK2Node_IfThenElse* Allowed = G.Branch(G.Out(Can, QCN::Result));
    G.Then(Can, Allowed);
    G.Exec(Allowed->GetElsePin(), G.ReturnBool(false));

    UK2Node_CallFunction* Get = G.Own(QCN::GetInventory);
    G.Link(G.Input(QCN::Character), G.In(Get, QCN::Character));
    UK2Node_CallFunction* Find = G.Own(QCN::FindStack);
    G.Link(G.Out(Get, QCN::Inventory), G.In(Find, QCN::Inventory));
    UK2Node_CallFunction* Use = G.On(G.Out(Find, QCN::Stack), Refs.Consumable, TEXT("UseConsumable"));
    G.Link(G.Input(QCN::Character), G.In(Use, QCN::Character));
    G.Chain(Allowed->GetThenPin(), { Get, Find, Use });
    UK2Node_MacroInstance* Sounds = PlayUseSounds(G, Refs);
    G.Link(G.Out(Use, UEdGraphSchema_K2::PN_Then), QuickConsumableBuild::ExecIn(Sounds));
    G.Exec(PinOf(Sounds, TEXT("Completed")), G.ReturnBool(true));
}
} // namespace QuickConsumableStackDetail

void QuickConsumableBuild::BuildStackFunctions(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs)
{
    using namespace QuickConsumableStackDetail;
    BuildFunction(Blueprint, Refs, QCN::GetInventory, &BuildGetInventory);
    BuildFunction(Blueprint, Refs, QCN::FindStackOfClass, &BuildFindStackOfClass);
    BuildFunction(Blueprint, Refs, QCN::FindStack, &BuildFindStack);
    BuildFunction(Blueprint, Refs, QCN::CanUse, &BuildCanUse);
    BuildFunction(Blueprint, Refs, QCN::TryUse, &BuildTryUse);
}
