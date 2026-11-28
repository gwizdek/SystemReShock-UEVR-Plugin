#pragma once

#include "CoreMinimal.h"
#include "MenuGen/MenuGenGraph.h"

struct FExplosivesRefs;
class UK2Node_CallFunction;
class UK2Node_DynamicCast;
class UK2Node_FunctionResult;
class UK2Node_IfThenElse;
class UK2Node_VariableSet;

// Builds one graph of the explosives handler component on top of FMenuGenGraph. It offers the
// steps the graphs are made of: read a variable, call a function, combine Booleans, branch,
// return. Every failed link is counted in Errors, so the generator can refuse to save a graph
// that is not complete.
class FExplosivesGraph
{
public:
    FExplosivesGraph(UEdGraph* Graph, const FExplosivesRefs& InRefs);
    // For a generator without the explosives' references, such as QuickConsumableSource.
    // IsCategory, ReturnCategory and SetCategory then log an error.
    explicit FExplosivesGraph(UEdGraph* Graph);

    const FExplosivesRefs& Refs;
    // Failed links and missing nodes since the generator started.
    static int32 Errors;

    FMenuGenGraph& Nodes() { return G; }

    // ---- Values
    // A variable of this Blueprint. A graph reads each variable through one Get node.
    UEdGraphPin* Var(FName Variable);
    // A variable of the object at Target. Owner is the class that has the variable.
    UEdGraphPin* Member(UEdGraphPin* Target, UClass* Owner, FName Variable);
    // An input of the function, from its entry node.
    UEdGraphPin* Input(FName Name);
    static UEdGraphPin* Out(UEdGraphNode* Node, FName Name);
    static UEdGraphPin* In(UEdGraphNode* Node, FName Name);
    static UEdGraphPin* ReturnValue(UEdGraphNode* Node);

    // ---- Calls
    // A function of this Blueprint or of its parent classes, on self.
    UK2Node_CallFunction* Own(FName Function);
    UK2Node_CallFunction* On(UEdGraphPin* Target, UClass* Owner, FName Function);
    UK2Node_CallFunction* Library(UClass* Library, FName Function);
    // An interface call that does nothing when Target does not implement the interface.
    UK2Node_CallFunction* Message(UEdGraphPin* Target, UClass* Interface, FName Function);
    UK2Node_DynamicCast* Cast(UEdGraphPin* Object, UClass* To, bool bPure);
    UK2Node_VariableSet* Set(FName Variable, UEdGraphPin* Value);

    // ---- Booleans; each returns the output pin of a pure node.
    UEdGraphPin* IsValid(UEdGraphPin* Object);
    UEdGraphPin* Not(UEdGraphPin* A);
    UEdGraphPin* And(UEdGraphPin* A, UEdGraphPin* B);
    UEdGraphPin* Or(UEdGraphPin* A, UEdGraphPin* B);
    // One AND node with a pin for each input.
    UEdGraphPin* AllOf(const TArray<UEdGraphPin*>& Inputs);
    UEdGraphPin* BoolEquals(UEdGraphPin* A, UEdGraphPin* B);
    // Category == Value. The value is an enum literal, so the graph shows its name.
    UEdGraphPin* IsCategory(UEdGraphPin* Category, int64 Value);

    // ---- Flow
    UK2Node_IfThenElse* Branch(UEdGraphPin* Condition);
    // A return node of the function. The first call gives the node the function was made with,
    // later calls add more. The Bool and Category forms set the output Result.
    UK2Node_FunctionResult* Return();
    UK2Node_FunctionResult* ReturnBool(bool bValue);
    UK2Node_FunctionResult* ReturnCategory(int64 Value);
    UEdGraphNode* Entry();
    bool Link(UEdGraphPin* From, UEdGraphPin* To);
    // Links the exec output "then" of From to To.
    bool Then(UEdGraphNode* From, UEdGraphNode* To);
    // Links an exec output pin to To.
    bool Exec(UEdGraphPin* From, UEdGraphNode* To);
    // Links From to the first node, then each node to the next.
    void Chain(UEdGraphPin* From, const TArray<UEdGraphNode*>& Nodes);
    void Chain(UEdGraphNode* From, const TArray<UEdGraphNode*>& Nodes);

    // ---- Pin defaults
    void SetDefault(UEdGraphNode* Node, FName Pin, const FString& Value);
    void SetCategory(UEdGraphNode* Node, FName Pin, int64 Value);
    void SetObject(UEdGraphNode* Node, FName Pin, UObject* Value);

private:
    UClass* OwnClass() const;
    UEdGraphPin* Checked(UEdGraphPin* Pin);

    FMenuGenGraph G;
    TMap<FName, UEdGraphPin*> VarPins;
    bool bPrimaryReturnUsed = false;
};
