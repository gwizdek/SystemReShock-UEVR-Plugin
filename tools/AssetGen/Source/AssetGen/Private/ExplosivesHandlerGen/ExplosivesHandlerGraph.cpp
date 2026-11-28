#include "ExplosivesHandlerGraph.h"

#include "AssetGenLog.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "ExplosivesHandlerRefs.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CommutativeAssociativeBinaryOperator.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_EnumLiteral.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Message.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"

int32 FExplosivesGraph::Errors = 0;

namespace
{
const FName ResultName(TEXT("Result"));
const FExplosivesRefs NoExplosivesRefs;
}

FExplosivesGraph::FExplosivesGraph(UEdGraph* Graph, const FExplosivesRefs& InRefs) : Refs(InRefs), G(Graph)
{
}

FExplosivesGraph::FExplosivesGraph(UEdGraph* Graph) : Refs(NoExplosivesRefs), G(Graph)
{
}

// ---- Values ---------------------------------------------------------------------------------

UEdGraphPin* FExplosivesGraph::Var(FName Variable)
{
    if (UEdGraphPin** Found = VarPins.Find(Variable))
    {
        return *Found;
    }
    UEdGraphPin* Pin = Checked(G.Pin(G.Get(Variable), Variable, EGPD_Output));
    VarPins.Add(Variable, Pin);
    return Pin;
}

UEdGraphPin* FExplosivesGraph::Member(UEdGraphPin* Target, UClass* Owner, FName Variable)
{
    UK2Node_VariableGet* Get = G.Get(Variable, Owner);
    Link(Target, G.SelfPin(Get));
    return Checked(G.Pin(Get, Variable, EGPD_Output));
}

UEdGraphPin* FExplosivesGraph::Input(FName Name)
{
    return Checked(G.Pin(G.Entry(), Name, EGPD_Output));
}

UEdGraphPin* FExplosivesGraph::Out(UEdGraphNode* Node, FName Name)
{
    UEdGraphPin* Pin = FMenuGenGraph::Pin(Node, Name, EGPD_Output);
    if (Pin == nullptr) ++Errors;
    return Pin;
}

UEdGraphPin* FExplosivesGraph::In(UEdGraphNode* Node, FName Name)
{
    UEdGraphPin* Pin = FMenuGenGraph::Pin(Node, Name, EGPD_Input);
    if (Pin == nullptr) ++Errors;
    return Pin;
}

UEdGraphPin* FExplosivesGraph::ReturnValue(UEdGraphNode* Node)
{
    return Out(Node, UEdGraphSchema_K2::PN_ReturnValue);
}

// ---- Calls ----------------------------------------------------------------------------------

UK2Node_CallFunction* FExplosivesGraph::Own(FName Function)
{
    UK2Node_CallFunction* Node = G.Call(OwnClass(), Function);
    if (Node == nullptr) ++Errors;
    return Node;
}

UK2Node_CallFunction* FExplosivesGraph::On(UEdGraphPin* Target, UClass* Owner, FName Function)
{
    UK2Node_CallFunction* Node = G.Call(Owner, Function);
    if (Node == nullptr)
    {
        ++Errors;
        return nullptr;
    }
    Link(Target, G.SelfPin(Node));
    return Node;
}

UK2Node_CallFunction* FExplosivesGraph::Library(UClass* LibraryClass, FName Function)
{
    UK2Node_CallFunction* Node = G.Call(LibraryClass, Function);
    if (Node == nullptr) ++Errors;
    return Node;
}

UK2Node_CallFunction* FExplosivesGraph::Message(UEdGraphPin* Target, UClass* Interface, FName Function)
{
    UFunction* Signature = Interface->FindFunctionByName(Function);
    if (Signature == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("No function %s on %s"), *Function.ToString(), *Interface->GetName());
        ++Errors;
        return nullptr;
    }
    UK2Node_Message* Node = G.Make<UK2Node_Message>([Signature](UK2Node_Message* Message) { Message->SetFromFunction(Signature); });
    Link(Target, G.SelfPin(Node));
    return Node;
}

UK2Node_DynamicCast* FExplosivesGraph::Cast(UEdGraphPin* Object, UClass* To, bool bPure)
{
    UK2Node_DynamicCast* Node = G.Cast(To, bPure);
    Link(Object, Node->GetCastSourcePin());
    return Node;
}

UK2Node_VariableSet* FExplosivesGraph::Set(FName Variable, UEdGraphPin* Value)
{
    UK2Node_VariableSet* Node = G.Set(Variable);
    if (Value != nullptr)
    {
        Link(Value, In(Node, Variable));
    }
    return Node;
}

// ---- Booleans -------------------------------------------------------------------------------

UEdGraphPin* FExplosivesGraph::IsValid(UEdGraphPin* Object)
{
    UK2Node_CallFunction* Node = Library(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"));
    Link(Object, In(Node, TEXT("Object")));
    return ReturnValue(Node);
}

UEdGraphPin* FExplosivesGraph::Not(UEdGraphPin* A)
{
    UK2Node_CallFunction* Node = Library(UKismetMathLibrary::StaticClass(), TEXT("Not_PreBool"));
    Link(A, In(Node, TEXT("A")));
    return ReturnValue(Node);
}

UEdGraphPin* FExplosivesGraph::And(UEdGraphPin* A, UEdGraphPin* B)
{
    return AllOf({ A, B });
}

UEdGraphPin* FExplosivesGraph::Or(UEdGraphPin* A, UEdGraphPin* B)
{
    UK2Node_CallFunction* Node = Library(UKismetMathLibrary::StaticClass(), TEXT("BooleanOR"));
    Link(A, In(Node, TEXT("A")));
    Link(B, In(Node, TEXT("B")));
    return ReturnValue(Node);
}

UEdGraphPin* FExplosivesGraph::AllOf(const TArray<UEdGraphPin*>& Inputs)
{
    UFunction* Function = UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND"));
    UK2Node_CommutativeAssociativeBinaryOperator* Node = G.Make<UK2Node_CommutativeAssociativeBinaryOperator>(
        [Function](UK2Node_CommutativeAssociativeBinaryOperator* And) { And->SetFromFunction(Function); });
    for (int32 Extra = 2; Extra < Inputs.Num(); ++Extra)
    {
        Node->AddInputPin();
    }
    int32 Next = 0;
    for (UEdGraphPin* Pin : Node->Pins)
    {
        const bool bValueInput = Pin->Direction == EGPD_Input && !Pin->bHidden && Pin->PinName != UEdGraphSchema_K2::PN_Self;
        if (bValueInput && Next < Inputs.Num())
        {
            Link(Inputs[Next++], Pin);
        }
    }
    return ReturnValue(Node);
}

UEdGraphPin* FExplosivesGraph::BoolEquals(UEdGraphPin* A, UEdGraphPin* B)
{
    UK2Node_CallFunction* Node = Library(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_BoolBool"));
    Link(A, In(Node, TEXT("A")));
    Link(B, In(Node, TEXT("B")));
    return ReturnValue(Node);
}

UEdGraphPin* FExplosivesGraph::IsCategory(UEdGraphPin* Category, int64 Value)
{
    UEnum* Enum = Refs.Category;
    if (Enum == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("IsCategory needs the explosives references"));
        ++Errors;
        return nullptr;
    }
    UK2Node_EnumLiteral* Literal = G.Make<UK2Node_EnumLiteral>([Enum](UK2Node_EnumLiteral* Node) { Node->Enum = Enum; });
    SetCategory(Literal, UK2Node_EnumLiteral::GetEnumInputPinName(), Value);
    UK2Node_CallFunction* Node = Library(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ByteByte"));
    Link(Category, In(Node, TEXT("A")));
    Link(ReturnValue(Literal), In(Node, TEXT("B")));
    return ReturnValue(Node);
}

// ---- Flow -----------------------------------------------------------------------------------

UK2Node_IfThenElse* FExplosivesGraph::Branch(UEdGraphPin* Condition)
{
    UK2Node_IfThenElse* Node = G.Branch();
    Link(Condition, Node->GetConditionPin());
    return Node;
}

UK2Node_FunctionResult* FExplosivesGraph::Return()
{
    if (!bPrimaryReturnUsed && G.Result() != nullptr)
    {
        bPrimaryReturnUsed = true;
        return G.Result();
    }
    return G.Make<UK2Node_FunctionResult>([](UK2Node_FunctionResult*) {});
}

UK2Node_FunctionResult* FExplosivesGraph::ReturnBool(bool bValue)
{
    UK2Node_FunctionResult* Node = Return();
    SetDefault(Node, ResultName, bValue ? TEXT("true") : TEXT("false"));
    return Node;
}

UK2Node_FunctionResult* FExplosivesGraph::ReturnCategory(int64 Value)
{
    UK2Node_FunctionResult* Node = Return();
    SetCategory(Node, ResultName, Value);
    return Node;
}

UEdGraphNode* FExplosivesGraph::Entry()
{
    return G.Entry();
}

bool FExplosivesGraph::Link(UEdGraphPin* From, UEdGraphPin* To)
{
    if (G.Link(From, To)) return true;
    ++Errors;
    return false;
}

bool FExplosivesGraph::Then(UEdGraphNode* From, UEdGraphNode* To)
{
    return Exec(Out(From, UEdGraphSchema_K2::PN_Then), To);
}

bool FExplosivesGraph::Exec(UEdGraphPin* From, UEdGraphNode* To)
{
    return Link(From, In(To, UEdGraphSchema_K2::PN_Execute));
}

void FExplosivesGraph::Chain(UEdGraphPin* From, const TArray<UEdGraphNode*>& Nodes)
{
    if (Nodes.Num() == 0) return;
    Exec(From, Nodes[0]);
    for (int32 Index = 1; Index < Nodes.Num(); ++Index)
    {
        Then(Nodes[Index - 1], Nodes[Index]);
    }
}

void FExplosivesGraph::Chain(UEdGraphNode* From, const TArray<UEdGraphNode*>& Nodes)
{
    Chain(Out(From, UEdGraphSchema_K2::PN_Then), Nodes);
}

// ---- Pin defaults ---------------------------------------------------------------------------

void FExplosivesGraph::SetDefault(UEdGraphNode* Node, FName Pin, const FString& Value)
{
    if (!G.SetDefault(Node, Pin, Value)) ++Errors;
}

void FExplosivesGraph::SetCategory(UEdGraphNode* Node, FName Pin, int64 Value)
{
    if (Refs.Category == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("SetCategory needs the explosives references"));
        ++Errors;
        return;
    }
    SetDefault(Node, Pin, Refs.Category->GetNameStringByValue(Value));
}

void FExplosivesGraph::SetObject(UEdGraphNode* Node, FName Pin, UObject* Value)
{
    if (!G.SetDefaultObject(Node, Pin, Value)) ++Errors;
}

UClass* FExplosivesGraph::OwnClass() const
{
    return FBlueprintEditorUtils::FindBlueprintForGraphChecked(G.GetGraph())->GeneratedClass;
}

UEdGraphPin* FExplosivesGraph::Checked(UEdGraphPin* Pin)
{
    if (Pin == nullptr) ++Errors;
    return Pin;
}
