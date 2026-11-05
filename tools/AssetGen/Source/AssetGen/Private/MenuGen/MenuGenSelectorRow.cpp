#include "MenuGenSelectorRow.h"

#include "AssetGenLog.h"
#include "Blueprint/UserWidget.h"
#include "EdGraphSchema_K2.h"
#include "Kismet/KismetMathLibrary.h"
#include "MenuGenBlueprint.h"
#include "MenuGenGraph.h"
#include "MenuGenTypes.h"

using namespace MenuGenPins;

namespace
{
// Override body: parent call, then MultiSelectorElements = Choices. The game's
// InitializeMenuListItem calls it after clearing the elements and before making the pips.
void SelectorRowPopulate(FMenuGenBlueprint& BP)
{
    FMenuGenGraph G(BP.AddOverride(TEXT("PopulateUniqueSettings")));
    UEdGraphNode* Set = G.Set(TEXT("MultiSelectorElements"));
    G.Then(G.Start(), Set);
    G.Link(G.Get(TEXT("Choices")), TEXT("Choices"), Set, TEXT("MultiSelectorElements"));
    if (G.Result() != nullptr) G.Then(Set, G.Result());
}

// Override body: parent call, then SetSelectedMultiSelectorPip(Variable).
void SelectorRowSelect(FMenuGenBlueprint& BP, const TCHAR* Function, const TCHAR* Variable)
{
    FMenuGenGraph G(BP.AddOverride(Function));
    UEdGraphNode* Call = G.Call(BP.Class(), TEXT("SetSelectedMultiSelectorPip"));
    G.Then(G.Start(), Call);
    G.Link(G.Get(Variable), Variable, Call, TEXT("NewSelectedPipIndex"));
    if (G.Result() != nullptr) G.Then(Call, G.Result());
}

// Override body: Compare(SelectedIndex, Variable) into the output pin.
void SelectorRowCompare(FMenuGenBlueprint& BP, const TCHAR* Function, const TCHAR* Variable, const TCHAR* Compare, const TCHAR* OutPin)
{
    FMenuGenGraph G(BP.AddOverride(Function));
    UEdGraphNode* Cmp = G.Call(UKismetMathLibrary::StaticClass(), Compare);
    G.Link(G.Get(TEXT("SelectedIndex")), TEXT("SelectedIndex"), Cmp, TEXT("A"));
    G.Link(G.Get(Variable), Variable, Cmp, TEXT("B"));
    G.Link(Cmp, UEdGraphSchema_K2::PN_ReturnValue, G.Result(), OutPin);
    G.Then(G.Entry(), G.Result());
}

void SelectorRowAccept(FMenuGenBlueprint& BP)
{
    FMenuGenGraph G(BP.AddOverride(TEXT("AcceptCurrentValue")));
    UEdGraphNode* Set = G.Set(TEXT("SavedValue"));
    G.Then(G.Start(), Set);
    G.Link(G.Get(TEXT("SelectedIndex")), TEXT("SelectedIndex"), Set, TEXT("SavedValue"));
    if (G.Result() != nullptr) G.Then(Set, G.Result());
}

// Sets a property of a row instance, which belongs to the dummy parent classes and has no C++ member.
template <class PropertyType>
PropertyType* SelectorRowProperty(UObject* Row, const TCHAR* Name)
{
    PropertyType* Property = FindFProperty<PropertyType>(Row->GetClass(), Name);
    if (Property == nullptr) UE_LOG(LogAssetGen, Error, TEXT("%s has no property %s"), *Row->GetClass()->GetName(), Name);
    return Property;
}

void SelectorRowSetChoices(UObject* Row, const TArray<const TCHAR*>& Choices)
{
    FArrayProperty* Property = SelectorRowProperty<FArrayProperty>(Row, TEXT("Choices"));
    if (Property == nullptr) return;
    FScriptArrayHelper Array(Property, Property->ContainerPtrToValuePtr<void>(Row));
    Array.Resize(Choices.Num());
    auto* Inner = CastFieldChecked<FTextProperty>(Property->Inner);
    for (int32 i = 0; i < Choices.Num(); ++i)
    {
        Inner->SetPropertyValue(Array.GetRawPtr(i), FText::FromString(Choices[i]));
    }
}
} // namespace

bool MenuGenSelectorRow::Members(FMenuGenBlueprint& BP)
{
    BP.AddVariable(TEXT("SettingName"), Name(), true);
    BP.AddVariable(TEXT("SavedValue"), Int(), true);
    BP.AddVariable(TEXT("DefaultValue"), Int(), true);
    BP.AddVariable(TEXT("Choices"), Array(Text()), true);
    return true;
}

bool MenuGenSelectorRow::Logic(FMenuGenBlueprint& BP)
{
    SelectorRowPopulate(BP);
    SelectorRowSelect(BP, TEXT("UpdateVisuals"), TEXT("SavedValue"));
    SelectorRowSelect(BP, TEXT("SelectDefaultValue"), TEXT("DefaultValue"));
    SelectorRowCompare(BP, TEXT("IsDirty"), TEXT("SavedValue"), TEXT("NotEqual_IntInt"), TEXT("IsDirty"));
    SelectorRowCompare(BP, TEXT("IsDefault"), TEXT("DefaultValue"), TEXT("EqualEqual_IntInt"), TEXT("Result"));
    SelectorRowAccept(BP);
    return true;
}

void MenuGenSelectorRow::Fill(UUserWidget* Row, const FSpec& Spec)
{
    if (auto* P = SelectorRowProperty<FTextProperty>(Row, TEXT("ItemName"))) P->SetPropertyValue_InContainer(Row, FText::FromString(Spec.Label));
    if (auto* P = SelectorRowProperty<FTextProperty>(Row, TEXT("ItemDescription"))) P->SetPropertyValue_InContainer(Row, FText::FromString(Spec.Description));
    if (auto* P = SelectorRowProperty<FNameProperty>(Row, TEXT("SettingName"))) P->SetPropertyValue_InContainer(Row, FName(Spec.Setting));
    if (auto* P = SelectorRowProperty<FIntProperty>(Row, TEXT("DefaultValue"))) P->SetPropertyValue_InContainer(Row, Spec.Default);
    if (auto* P = SelectorRowProperty<FIntProperty>(Row, TEXT("SavedValue"))) P->SetPropertyValue_InContainer(Row, Spec.Default);
    SelectorRowSetChoices(Row, Spec.Choices);
}
