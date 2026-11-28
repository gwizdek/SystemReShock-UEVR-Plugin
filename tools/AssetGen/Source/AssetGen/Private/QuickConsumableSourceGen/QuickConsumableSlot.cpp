#include "QuickConsumableBuild.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EdGraphSchema_K2.h"
#include "ExplosivesHandlerGen/ExplosivesHandlerGraph.h"
#include "K2Node_CallFunction.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Self.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "QuickConsumableRefs.h"

namespace QCN = QuickConsumableNames;
using QuickConsumableBuild::PinOf;

namespace QuickConsumableSlotDetail
{
// The patch and battery materials read their EmissiveStrength from the mesh's custom primitive
// data at this index. The game's pawn sets it to 1 on its weapon mesh (SetEmissiveStrength); at
// the default 0 the item's logo does not glow.
constexpr int32 EmissiveStrengthIndex = 5;

UK2Node_CallFunction* SetSlotEmissive(FExplosivesGraph& G)
{
    UK2Node_CallFunction* Node = G.On(G.Var(QCN::SlotMesh), UPrimitiveComponent::StaticClass(), TEXT("SetCustomPrimitiveDataFloat"));
    G.SetDefault(Node, TEXT("DataIndex"), FString::FromInt(EmissiveStrengthIndex));
    G.SetDefault(Node, TEXT("Value"), TEXT("1.0"));
    return Node;
}

UK2Node_CallFunction* SetSlotVisible(FExplosivesGraph& G, bool bVisible)
{
    UK2Node_CallFunction* Node = G.On(G.Var(QCN::SlotMesh), USceneComponent::StaticClass(), TEXT("SetVisibility"));
    G.SetDefault(Node, TEXT("bNewVisibility"), bVisible ? TEXT("true") : TEXT("false"));
    return Node;
}

UK2Node_VariableSet* SetEnabled(FExplosivesGraph& G, bool bEnabled)
{
    UK2Node_VariableSet* Node = G.Set(QCN::IsEnabled, nullptr);
    G.SetDefault(Node, QCN::IsEnabled, bEnabled ? TEXT("true") : TEXT("false"));
    return Node;
}

// The item's mesh with its glowing logo, and its material on every slot of the mesh, as
// _BP_VRBody.ShowSlotMesh does.
// Only when the class differs from the one shown: both batteries share a mesh but not a material.
void BuildShowStack(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UEdGraphPin* Stack = G.Input(QCN::Stack);
    UK2Node_CallFunction* ClassOf = G.Library(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"));
    G.Link(Stack, G.In(ClassOf, TEXT("Object")));
    UK2Node_CallFunction* Differs = G.Library(UKismetMathLibrary::StaticClass(), TEXT("NotEqual_ClassClass"));
    G.Link(G.ReturnValue(ClassOf), G.In(Differs, TEXT("A")));
    G.Link(G.Var(QCN::ShownClass), G.In(Differs, TEXT("B")));
    UK2Node_IfThenElse* Changed = G.Branch(G.ReturnValue(Differs));
    G.Then(G.Entry(), Changed);

    UK2Node_CallFunction* SetMesh = G.On(G.Var(QCN::SlotMesh), USkeletalMeshComponent::StaticClass(), TEXT("SetSkeletalMesh"));
    G.Link(G.Out(G.On(Stack, Refs.Consumable, TEXT("GetDisplayMesh")), TEXT("SkeletalMesh")), G.In(SetMesh, TEXT("NewMesh")));
    G.Exec(Changed->GetThenPin(), SetMesh);
    UK2Node_CallFunction* Emissive = SetSlotEmissive(G);
    G.Then(SetMesh, Emissive);
    UK2Node_CallFunction* Count = G.On(G.Var(QCN::SlotMesh), UPrimitiveComponent::StaticClass(), TEXT("GetNumMaterials"));
    UK2Node_CallFunction* Last = G.Library(UKismetMathLibrary::StaticClass(), TEXT("Subtract_IntInt"));
    G.Link(G.ReturnValue(Count), G.In(Last, TEXT("A")));
    G.SetDefault(Last, TEXT("B"), TEXT("1"));
    UK2Node_MacroInstance* Loop = QuickConsumableBuild::ForLoop(G, Refs, G.ReturnValue(Last));
    G.Link(G.Out(Emissive, UEdGraphSchema_K2::PN_Then), QuickConsumableBuild::ExecIn(Loop));

    UK2Node_CallFunction* SetMaterial = G.On(G.Var(QCN::SlotMesh), UPrimitiveComponent::StaticClass(), TEXT("SetMaterial"));
    G.Link(PinOf(Loop, TEXT("Index")), G.In(SetMaterial, TEXT("ElementIndex")));
    G.Link(G.Member(Stack, Refs.Consumable, TEXT("DisplayMeshMaterial")), G.In(SetMaterial, TEXT("Material")));
    G.Exec(PinOf(Loop, TEXT("LoopBody")), SetMaterial);
    G.Exec(PinOf(Loop, TEXT("Completed")), G.Set(QCN::ShownClass, G.ReturnValue(ClassOf)));
}

// When the slot hides while a hand holds this source, the hand lets go. The hand's TryRelease
// also calls this source's TryRelease.
void ReleaseHolder(FExplosivesGraph& G, const FQuickConsumableRefs& Refs, UEdGraphPin* After)
{
    UEdGraphPin* Holder = G.Var(QCN::HandInteractionRef);
    UK2Node_IfThenElse* Snapped = G.Branch(G.And(G.Var(QCN::IsSnapping), G.IsValid(Holder)));
    G.Exec(After, Snapped);
    UK2Node_CallFunction* Same = G.Library(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ObjectObject"));
    G.Link(G.Member(Holder, Refs.Hand, QCN::ActiveInteractionSource), G.In(Same, TEXT("A")));
    G.Link(G.Out(G.Nodes().Self(), UEdGraphSchema_K2::PN_Self), G.In(Same, TEXT("B")));
    UK2Node_IfThenElse* Mine = G.Branch(G.ReturnValue(Same));
    G.Exec(Snapped->GetThenPin(), Mine);
    G.Exec(Mine->GetThenPin(), G.On(Holder, Refs.Hand, TEXT("TryRelease")));
}

// Shows the slot when Enabled and the inventory has a stack, and hides it otherwise.
void BuildUpdateSlot(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_CallFunction* Find = G.Own(QCN::FindStack);
    G.Link(G.Input(QCN::Inventory), G.In(Find, QCN::Inventory));
    G.Then(G.Entry(), Find);
    UEdGraphPin* Stack = G.Out(Find, QCN::Stack);
    UK2Node_IfThenElse* Shown = G.Branch(G.And(G.Input(QCN::Enabled), G.IsValid(Stack)));
    G.Then(Find, Shown);

    UK2Node_CallFunction* Show = G.Own(QCN::ShowStack);
    G.Link(Stack, G.In(Show, QCN::Stack));
    G.Chain(Shown->GetThenPin(), { Show, SetEnabled(G, true), SetSlotVisible(G, true) });
    UK2Node_CallFunction* Hide = SetSlotVisible(G, false);
    G.Chain(Shown->GetElsePin(), { SetEnabled(G, false), Hide });
    ReleaseHolder(G, Refs, G.Out(Hide, UEdGraphSchema_K2::PN_Then));
}

// The VR body calls this when the preferred battery changes.
void BuildSetItemClasses(FExplosivesGraph& G, const FQuickConsumableRefs& Refs)
{
    UK2Node_CallFunction* Update = G.Own(QCN::UpdateSlot);
    G.Link(G.Input(QCN::Inventory), G.In(Update, QCN::Inventory));
    G.Link(G.Input(QCN::Enabled), G.In(Update, QCN::Enabled));
    G.Chain(G.Entry(), { G.Set(QCN::ItemClasses, G.Input(QCN::Classes)), Update });
}
} // namespace QuickConsumableSlotDetail

void QuickConsumableBuild::BuildSlotFunctions(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs)
{
    using namespace QuickConsumableSlotDetail;
    BuildFunction(Blueprint, Refs, QCN::ShowStack, &BuildShowStack);
    BuildFunction(Blueprint, Refs, QCN::UpdateSlot, &BuildUpdateSlot);
    BuildFunction(Blueprint, Refs, QCN::SetItemClasses, &BuildSetItemClasses);
}
