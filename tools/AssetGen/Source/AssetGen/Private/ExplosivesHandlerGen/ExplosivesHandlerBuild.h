#pragma once

#include "CoreMinimal.h"

class FExplosivesGraph;
class FMenuGenBlueprint;
class UEdGraph;
class UK2Node_CallFunction;
class USoundBase;
struct FExplosivesRefs;

// Member names of _BP_ExplosivesHandlerComponent (documentation\explosives.md, "The explosives
// handler"). Other Blueprints and the plugin use these names, so keep them stable.
namespace ExplosivesHandlerNames
{
// Variables
constexpr const TCHAR* VRBodyRef = TEXT("VRBodyRef");
constexpr const TCHAR* HandInteraction = TEXT("HandInteraction");
constexpr const TCHAR* HeldExplosive = TEXT("HeldExplosive");
constexpr const TCHAR* bHeldExplosiveArmed = TEXT("bHeldExplosiveArmed");
constexpr const TCHAR* bHeldExplosiveDisarming = TEXT("bHeldExplosiveDisarming");
constexpr const TCHAR* DisarmAnimationTimer = TEXT("DisarmAnimationTimer");
constexpr const TCHAR* HeldExplosiveMesh = TEXT("HeldExplosiveMesh");
constexpr const TCHAR* ExplosiveSlotSocketName = TEXT("ExplosiveSlotSocketName");
constexpr const TCHAR* ExplosiveSlotReach = TEXT("ExplosiveSlotReach");
constexpr const TCHAR* FuseBeepTimer = TEXT("FuseBeepTimer");
constexpr const TCHAR* HeldGrenadeOffset = TEXT("HeldGrenadeOffset");
constexpr const TCHAR* HeldMineOffset = TEXT("HeldMineOffset");

// Functions and events
constexpr const TCHAR* IsHoldingExplosive = TEXT("IsHoldingExplosive");
constexpr const TCHAR* GetHeldExplosiveCategory = TEXT("GetHeldExplosiveCategory");
constexpr const TCHAR* CanTakeFromSlot = TEXT("CanTakeFromSlot");
constexpr const TCHAR* TryTakeFromSlot = TEXT("TryTakeFromSlot");
constexpr const TCHAR* TakeHeldExplosive = TEXT("TakeHeldExplosive");
constexpr const TCHAR* ShowHeldExplosiveMesh = TEXT("ShowHeldExplosiveMesh");
constexpr const TCHAR* ReleaseHeldExplosive = TEXT("ReleaseHeldExplosive");
constexpr const TCHAR* TryReturnToBackpack = TEXT("TryReturnToBackpack");
constexpr const TCHAR* SetHeldExplosiveArmed = TEXT("SetHeldExplosiveArmed");
constexpr const TCHAR* FuseBeep = TEXT("FuseBeep");
constexpr const TCHAR* EndDisarmAnimation = TEXT("EndDisarmAnimation");

// Parameters
constexpr const TCHAR* Result = TEXT("Result");
constexpr const TCHAR* Manager = TEXT("Manager");
constexpr const TCHAR* bArmed = TEXT("bArmed");
} // namespace ExplosivesHandlerNames

namespace ExplosivesHandlerBuild
{
// The variables, the function signatures and the three events, without any logic. The bodies
// call the functions, so these must exist and be compiled first.
void AddMembers(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs);

// IsHoldingExplosive, GetHeldExplosiveCategory, CanTakeFromSlot, TryTakeFromSlot, TakeHeldExplosive.
void BuildSlotFunctions(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs);

// ShowHeldExplosiveMesh, ReleaseHeldExplosive, TryReturnToBackpack, SetHeldExplosiveArmed.
void BuildHeldFunctions(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs);

// BeginPlay, Tick, FuseBeep and EndDisarmAnimation.
void BuildEventGraph(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs);

// The function graph with this name, or null (logged).
UEdGraph* FunctionGraph(FMenuGenBlueprint& Blueprint, FName Name);

// Spawn Sound Attached of Sound to HeldExplosiveMesh.
UK2Node_CallFunction* SoundAtHeldMesh(FExplosivesGraph& G, USoundBase* Sound);
} // namespace ExplosivesHandlerBuild
