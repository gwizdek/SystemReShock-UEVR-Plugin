#include "ExplosivesHandlerLayout.h"

#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"

namespace
{
constexpr int32 ColumnWidth = 560;
constexpr int32 RowHeight = 640;
constexpr int32 PureTop = 180;
constexpr int32 PureStep = 110;
constexpr int32 PureIndent = 300;

bool IsExecPin(const UEdGraphPin* Pin)
{
    return Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec;
}

bool HasExec(const UEdGraphNode* Node)
{
    return Node->Pins.ContainsByPredicate([](const UEdGraphPin* Pin) { return IsExecPin(Pin); });
}

// An exec node that nothing runs into: a function entry or an event.
bool IsRoot(const UEdGraphNode* Node)
{
    if (!HasExec(Node)) return false;
    return !Node->Pins.ContainsByPredicate([](const UEdGraphPin* Pin)
    {
        return IsExecPin(Pin) && Pin->Direction == EGPD_Input && Pin->LinkedTo.Num() > 0;
    });
}

struct FLayout
{
    TSet<UEdGraphNode*> Placed;
    int32 NextRow = 0;

    void PlaceExec(UEdGraphNode* Node, int32 Column, int32 Row);
    void PlacePureInputs(UEdGraphNode* Consumer, int32 X, int32& Y);
};

void FLayout::PlacePureInputs(UEdGraphNode* Consumer, int32 X, int32& Y)
{
    for (UEdGraphPin* Pin : Consumer->Pins)
    {
        if (Pin->Direction != EGPD_Input || IsExecPin(Pin)) continue;
        for (UEdGraphPin* Link : Pin->LinkedTo)
        {
            UEdGraphNode* Source = Link->GetOwningNode();
            if (HasExec(Source) || Placed.Contains(Source)) continue;
            Placed.Add(Source);
            Source->NodePosX = X;
            Source->NodePosY = Y;
            Y += PureStep;
            PlacePureInputs(Source, X - PureIndent, Y);
        }
    }
}

void FLayout::PlaceExec(UEdGraphNode* Node, int32 Column, int32 Row)
{
    if (Placed.Contains(Node)) return;
    Placed.Add(Node);
    Node->NodePosX = Column * ColumnWidth;
    Node->NodePosY = Row * RowHeight;
    int32 PureY = Node->NodePosY + PureTop;
    PlacePureInputs(Node, Node->NodePosX, PureY);

    bool bFirstOutput = true;
    for (UEdGraphPin* Pin : Node->Pins)
    {
        if (Pin->Direction != EGPD_Output || !IsExecPin(Pin) || Pin->LinkedTo.Num() == 0) continue;
        UEdGraphNode* Next = Pin->LinkedTo[0]->GetOwningNode();
        if (Placed.Contains(Next)) continue;
        const int32 NextRowIndex = bFirstOutput ? Row : ++NextRow;
        bFirstOutput = false;
        PlaceExec(Next, Column + 1, NextRowIndex);
    }
}
} // namespace

void ExplosivesHandlerLayout::Arrange(UEdGraph* Graph)
{
    FLayout Layout;
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        if (!IsRoot(Node)) continue;
        Layout.PlaceExec(Node, 0, Layout.NextRow);
        ++Layout.NextRow;
    }
}
