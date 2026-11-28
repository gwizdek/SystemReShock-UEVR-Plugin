#include "QuickConsumableBuild.h"

#include "AssetGenLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "ExplosivesHandlerGen/ExplosivesHandlerBuild.h"
#include "ExplosivesHandlerGen/ExplosivesHandlerGraph.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_MacroInstance.h"
#include "MenuGen/MenuGenBlueprint.h"
#include "MenuGen/MenuGenGraph.h"
#include "MenuGen/MenuGenTypes.h"
#include "QuickConsumableRefs.h"
#include "Sound/SoundBase.h"

using namespace MenuGenPins;
namespace QCN = QuickConsumableNames;

namespace QuickConsumableMembersDetail
{
FMenuGenParam SourceParam(FName Name, const FEdGraphPinType& Type)
{
    return FMenuGenParam{ Name, Type };
}

FEdGraphPinType ClassType(UClass* MetaClass)
{
    FEdGraphPinType Type = Simple(UEdGraphSchema_K2::PC_Class);
    Type.PinSubCategoryObject = MetaClass;
    return Type;
}

// A Const function may only read the component; the editor shows the "Const" box ticked.
void AddConstFunction(FMenuGenBlueprint& BP, FName Name, const TArray<FMenuGenParam>& Inputs, const TArray<FMenuGenParam>& Outputs)
{
    UEdGraph* Graph = BP.AddFunction(Name, Inputs, Outputs, false);
    FMenuGenGraph(Graph).Entry()->AddExtraFlags(FUNC_Const);
}

// ShownClass is a plain class: GetObjectClass returns one, and the graph only compares it.
// UseSounds are the cues the game's use montage plays when it consumes the item; the items' own
// ConsumableSound is empty. The VR body sets them on each source.
void AddVariables(FMenuGenBlueprint& BP, const FQuickConsumableRefs& Refs)
{
    BP.AddVariable(QCN::ItemClasses, Array(ClassType(Refs.Consumable)), true);
    BP.AddVariable(QCN::SlotMesh, Object(USkeletalMeshComponent::StaticClass()));
    BP.AddVariable(QCN::ShownClass, ClassType(UObject::StaticClass()));
    BP.AddVariable(QCN::UseSounds, Array(Object(USoundBase::StaticClass())), true);
}

void AddFunctions(FMenuGenBlueprint& BP, const FQuickConsumableRefs& Refs)
{
    const FMenuGenParam Character = SourceParam(QCN::Character, Object(Refs.Character));
    const FMenuGenParam Inventory = SourceParam(QCN::Inventory, Object(Refs.Inventory));
    const FMenuGenParam Stack = SourceParam(QCN::Stack, Object(Refs.Consumable));
    const FMenuGenParam Result = SourceParam(QCN::Result, Bool());
    const FMenuGenParam Enabled = SourceParam(QCN::Enabled, Bool());
    AddConstFunction(BP, QCN::GetInventory, { Character }, { Inventory });
    AddConstFunction(BP, QCN::FindStackOfClass, { Inventory, SourceParam(QCN::ItemClass, ClassType(Refs.Consumable)) }, { Stack });
    AddConstFunction(BP, QCN::FindStack, { Inventory }, { Stack });
    AddConstFunction(BP, QCN::CanUse, { Character }, { Result });
    BP.AddFunction(QCN::TryUse, { Character }, { Result }, false);
    BP.AddFunction(QCN::ShowStack, { Stack }, {}, false);
    BP.AddFunction(QCN::UpdateSlot, { Inventory, Enabled }, {}, false);
    BP.AddFunction(QCN::SetItemClasses, { SourceParam(QCN::Classes, Array(ClassType(Refs.Consumable))), Inventory, Enabled }, {}, false);
}
} // namespace QuickConsumableMembersDetail

void QuickConsumableBuild::AddMembers(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs)
{
    QuickConsumableMembersDetail::AddVariables(Blueprint, Refs);
    QuickConsumableMembersDetail::AddFunctions(Blueprint, Refs);
}

void QuickConsumableBuild::BuildFunction(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs, FName Function, FQuickConsumableBody Build)
{
    UEdGraph* Graph = ExplosivesHandlerBuild::FunctionGraph(Blueprint, Function);
    if (Graph == nullptr)
    {
        ++FExplosivesGraph::Errors;
        return;
    }
    FExplosivesGraph G(Graph);
    Build(G, Refs);
}

UK2Node_MacroInstance* QuickConsumableBuild::ForEach(FExplosivesGraph& G, const FQuickConsumableRefs& Refs, UEdGraphPin* Array)
{
    UEdGraph* Macro = Refs.ForEachLoop;
    UK2Node_MacroInstance* Node = G.Nodes().Make<UK2Node_MacroInstance>([Macro](UK2Node_MacroInstance* Instance) { Instance->SetMacroGraph(Macro); });
    G.Link(Array, PinOf(Node, TEXT("Array")));
    // Linking the array makes the node take its type and create its pins again.
    UEdGraphPin* Element = PinOf(Node, TEXT("Array Element"));
    if (Element != nullptr && Element->PinType.PinCategory == UEdGraphSchema_K2::PC_Wildcard)
    {
        UE_LOG(LogAssetGen, Error, TEXT("%s: ForEachLoop did not take the array's type"), *G.Nodes().GetGraph()->GetName());
        ++FExplosivesGraph::Errors;
    }
    return Node;
}

UK2Node_MacroInstance* QuickConsumableBuild::ForLoop(FExplosivesGraph& G, const FQuickConsumableRefs& Refs, UEdGraphPin* Last)
{
    UEdGraph* Macro = Refs.ForLoop;
    UK2Node_MacroInstance* Node = G.Nodes().Make<UK2Node_MacroInstance>([Macro](UK2Node_MacroInstance* Instance) { Instance->SetMacroGraph(Macro); });
    G.SetDefault(Node, TEXT("FirstIndex"), TEXT("0"));
    G.Link(Last, PinOf(Node, TEXT("LastIndex")));
    return Node;
}

UEdGraphPin* QuickConsumableBuild::ExecIn(UK2Node_MacroInstance* Node)
{
    for (UEdGraphPin* Pin : Node != nullptr ? Node->Pins : TArray<UEdGraphPin*>())
    {
        if (Pin->Direction == EGPD_Input && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec)
        {
            return Pin;
        }
    }
    UE_LOG(LogAssetGen, Error, TEXT("Macro node has no exec input"));
    ++FExplosivesGraph::Errors;
    return nullptr;
}

UEdGraphPin* QuickConsumableBuild::PinOf(UK2Node_MacroInstance* Node, const TCHAR* Name)
{
    UEdGraphPin* Pin = Node != nullptr ? Node->FindPin(Name) : nullptr;
    if (Pin == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Macro node has no pin %s"), Name);
        ++FExplosivesGraph::Errors;
    }
    return Pin;
}
