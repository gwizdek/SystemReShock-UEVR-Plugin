#pragma once

#include "CoreMinimal.h"

class FExplosivesGraph;
class FMenuGenBlueprint;
class UEdGraph;
class UEdGraphPin;
class UK2Node_MacroInstance;
struct FQuickConsumableRefs;

// Member names of _BP_QuickConsumableSourceComponent
// (documentation\pr\quick-consumables-blueprints.md, "New class"). The VR body and the plugin use
// these names, so keep them stable.
namespace QuickConsumableNames
{
// Variables of the class
constexpr const TCHAR* ItemClasses = TEXT("ItemClasses");
constexpr const TCHAR* SlotMesh = TEXT("SlotMesh");
constexpr const TCHAR* ShownClass = TEXT("ShownClass");
constexpr const TCHAR* UseSounds = TEXT("UseSounds");

// Variables of the parent class and of the hand
constexpr const TCHAR* IsEnabled = TEXT("IsEnabled");
constexpr const TCHAR* IsSnapping = TEXT("IsSnapping");
constexpr const TCHAR* HandInteractionRef = TEXT("HandInteractionRef");
constexpr const TCHAR* ActiveInteractionSource = TEXT("ActiveInteractionSource");

// Functions
constexpr const TCHAR* GetInventory = TEXT("GetInventory");
constexpr const TCHAR* FindStackOfClass = TEXT("FindStackOfClass");
constexpr const TCHAR* FindStack = TEXT("FindStack");
constexpr const TCHAR* CanUse = TEXT("CanUse");
constexpr const TCHAR* TryUse = TEXT("TryUse");
constexpr const TCHAR* ShowStack = TEXT("ShowStack");
constexpr const TCHAR* UpdateSlot = TEXT("UpdateSlot");
constexpr const TCHAR* SetItemClasses = TEXT("SetItemClasses");

// Parameters
constexpr const TCHAR* Character = TEXT("Character");
constexpr const TCHAR* Inventory = TEXT("Inventory");
constexpr const TCHAR* ItemClass = TEXT("ItemClass");
constexpr const TCHAR* Stack = TEXT("Stack");
constexpr const TCHAR* Result = TEXT("Result");
constexpr const TCHAR* Enabled = TEXT("Enabled");
constexpr const TCHAR* Classes = TEXT("Classes");
} // namespace QuickConsumableNames

namespace QuickConsumableBuild
{
// The variables and the function signatures, without any logic. The bodies call the functions,
// so these must exist and be compiled first.
void AddMembers(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs);

// GetInventory, FindStackOfClass, FindStack, CanUse, TryUse.
void BuildStackFunctions(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs);

// ShowStack, UpdateSlot, SetItemClasses.
void BuildSlotFunctions(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs);

// Builds the body of the function graph with this name with Build. A missing graph counts as an
// error.
using FQuickConsumableBody = void (*)(FExplosivesGraph&, const FQuickConsumableRefs&);
void BuildFunction(FMenuGenBlueprint& Blueprint, const FQuickConsumableRefs& Refs, FName Function, FQuickConsumableBody Build);

// A ForEachLoop over Array. Its pins: "LoopBody", "Array Element", "Array Index", "Completed".
UK2Node_MacroInstance* ForEach(FExplosivesGraph& G, const FQuickConsumableRefs& Refs, UEdGraphPin* Array);

// A ForLoop from 0 to Last. Its pins: "LoopBody", "Index", "Completed".
UK2Node_MacroInstance* ForLoop(FExplosivesGraph& G, const FQuickConsumableRefs& Refs, UEdGraphPin* Last);

// The exec input of a macro node. Its name differs between the macros.
UEdGraphPin* ExecIn(UK2Node_MacroInstance* Node);

// The pin of a node with this name, looked up again after a node changed its pins.
UEdGraphPin* PinOf(UK2Node_MacroInstance* Node, const TCHAR* Name);
} // namespace QuickConsumableBuild
