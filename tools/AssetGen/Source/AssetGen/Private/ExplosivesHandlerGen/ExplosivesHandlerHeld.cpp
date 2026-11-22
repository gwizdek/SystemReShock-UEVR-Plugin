#include "ExplosivesHandlerBuild.h"

#include "Animation/AnimSequence.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ExplosivesHandlerGraph.h"
#include "ExplosivesHandlerRefs.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableSet.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundBase.h"

namespace N = ExplosivesHandlerNames;
namespace Category = ExplosivesItemCategory;
using ExplosivesHandlerBuild::FunctionGraph;
using ExplosivesHandlerBuild::SoundAtHeldMesh;

namespace
{
UK2Node_CallFunction* SetVisibility(FExplosivesGraph& G, bool bVisible)
{
    UK2Node_CallFunction* Node = G.On(G.Var(N::HeldExplosiveMesh), USceneComponent::StaticClass(), TEXT("SetVisibility"));
    G.SetDefault(Node, TEXT("bNewVisibility"), bVisible ? TEXT("true") : TEXT("false"));
    return Node;
}

// SetRelativeTransform(HeldMineOffset for a mine, else HeldGrenadeOffset).
UK2Node_CallFunction* PlaceMesh(FExplosivesGraph& G, UEdGraphPin* HeldCategory)
{
    UK2Node_CallFunction* Offset = G.Library(UKismetMathLibrary::StaticClass(), TEXT("SelectTransform"));
    G.Link(G.Var(N::HeldMineOffset), G.In(Offset, TEXT("A")));
    G.Link(G.Var(N::HeldGrenadeOffset), G.In(Offset, TEXT("B")));
    G.Link(G.IsCategory(HeldCategory, Category::HandheldProximityMine), G.In(Offset, TEXT("bPickA")));
    UK2Node_CallFunction* Place = G.On(G.Var(N::HeldExplosiveMesh), USceneComponent::StaticClass(), TEXT("K2_SetRelativeTransform"));
    G.Link(G.ReturnValue(Offset), G.In(Place, TEXT("NewTransform")));
    return Place;
}

// Loads the manager's DisplayMesh and sets it. The cast keeps the link valid whether or not the
// load node already gives a Skeletal Mesh.
TArray<UEdGraphNode*> SetMesh(FExplosivesGraph& G)
{
    UK2Node_CallFunction* Load = G.Library(UKismetSystemLibrary::StaticClass(), TEXT("LoadAsset_Blocking"));
    G.Link(G.Member(G.Var(N::HeldExplosive), G.Refs.Explosive, TEXT("DisplayMesh")), G.In(Load, TEXT("Asset")));
    UK2Node_DynamicCast* AsMesh = G.Cast(G.ReturnValue(Load), USkeletalMesh::StaticClass(), true);
    UK2Node_CallFunction* Set = G.On(G.Var(N::HeldExplosiveMesh), USkeletalMeshComponent::StaticClass(), TEXT("SetSkeletalMesh"));
    G.Link(AsMesh->GetCastResultPin(), G.In(Set, TEXT("NewMesh")));
    return { Load, Set };
}

// Loads the manager's AnimBP and runs it on the mesh. The node "Set Anim Instance Class" is the
// UFunction SetAnimClass, which takes any class.
TArray<UEdGraphNode*> SetAnimation(FExplosivesGraph& G)
{
    UK2Node_CallFunction* Load = G.Library(UKismetSystemLibrary::StaticClass(), TEXT("LoadClassAsset_Blocking"));
    G.Link(G.Member(G.Var(N::HeldExplosive), G.Refs.Explosive, TEXT("AnimBP")), G.In(Load, TEXT("AssetClass")));
    UK2Node_CallFunction* Set = G.On(G.Var(N::HeldExplosiveMesh), USkeletalMeshComponent::StaticClass(), TEXT("SetAnimClass"));
    G.Link(G.ReturnValue(Load), G.In(Set, TEXT("NewClass")));
    return { Load, Set };
}

// The grenade material's lights take their strength from custom primitive data index 5 and are
// dark without it. The game writes 1 - the player's Disable attribute there on WeaponMesh and on
// thrown explosives (PAWN_Hacker_Simple.SetEmissiveStrength, ExplosiveProjectile_Base), never on
// the VR body's mesh. The editor has no CoreGame module to read the pawn's value, so the held
// mesh gets the full strength.
constexpr int32 EmissiveStrengthDataIndex = 5;

UK2Node_CallFunction* SetEmissiveStrength(FExplosivesGraph& G)
{
    UK2Node_CallFunction* Node = G.On(G.Var(N::HeldExplosiveMesh), UPrimitiveComponent::StaticClass(), TEXT("SetCustomPrimitiveDataFloat"));
    G.SetDefault(Node, TEXT("DataIndex"), FString::FromInt(EmissiveStrengthDataIndex));
    G.SetDefault(Node, TEXT("Value"), TEXT("1.0"));
    return Node;
}

// The anim BP copies Prop1 to Prop8 from the VR rig for a grenade; a mine's parts stay still.
TArray<UEdGraphNode*> UseVRRig(FExplosivesGraph& G, UEdGraphPin* HeldCategory)
{
    UK2Node_CallFunction* GetAnim = G.On(G.Var(N::HeldExplosiveMesh), USkeletalMeshComponent::StaticClass(), TEXT("GetAnimInstance"));
    UEdGraphPin* Anim = G.ReturnValue(GetAnim);
    UK2Node_CallFunction* SetSource = G.Message(Anim, G.Refs.VRWeapon, TEXT("SetSourceMesh"));
    G.Link(G.Member(G.Var(N::VRBodyRef), G.Refs.VRBody, TEXT("VRBodyMesh")), G.In(SetSource, TEXT("SourceMesh")));
    UK2Node_CallFunction* UseSource = G.Message(Anim, G.Refs.VRWeapon, TEXT("UseSourceMesh"));
    G.Link(G.IsCategory(HeldCategory, Category::HandheldGrenade), G.In(UseSource, TEXT("Value")));
    return { SetSource, UseSource };
}

void BuildShowHeldExplosiveMesh(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::ShowHeldExplosiveMesh), Refs);
    UEdGraphPin* HeldCategory = G.Out(G.Own(N::GetHeldExplosiveCategory), N::Result);
    TArray<UEdGraphNode*> Steps = { PlaceMesh(G, HeldCategory) };
    Steps.Append(SetMesh(G));
    Steps.Append(SetAnimation(G));
    Steps.Append(UseVRRig(G, HeldCategory));
    Steps.Add(SetEmissiveStrength(G));
    Steps.Add(SetVisibility(G, true));
    G.Chain(G.Entry(), Steps);
}

void BuildReleaseHeldExplosive(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::ReleaseHeldExplosive), Refs);
    UK2Node_IfThenElse* Holding = G.Branch(G.Out(G.Own(N::IsHoldingExplosive), N::Result));
    UK2Node_CallFunction* Disarm = G.Own(N::SetHeldExplosiveArmed);
    G.SetDefault(Disarm, N::bArmed, TEXT("false"));
    UK2Node_VariableSet* Clear = G.Set(N::HeldExplosive, nullptr);
    UK2Node_CallFunction* SetCategory = G.On(G.Var(N::HandInteraction), Refs.Hand, TEXT("SetHeldItemCategory"));
    G.SetCategory(SetCategory, TEXT("ItemCategory"), Category::None);
    UK2Node_CallFunction* Update = G.On(G.Var(N::VRBodyRef), Refs.VRBody, TEXT("UpdateExplosiveSlot"));
    G.Then(G.Entry(), Holding);
    // The hand no longer holds the grenade, so its disarm animation ends with the release.
    G.Chain(Holding->GetThenPin(), { Disarm, G.Own(N::EndDisarmAnimation), Clear, SetCategory, SetVisibility(G, false), Update });
}

// The hand keeps its explosive when the grip opens, as the main hand keeps an equipped grenade.
// A grip release puts it back in two places: in the backpack zone over the shoulders, as the
// main hand's release there holsters its weapon, and at the slot, within the reach that taking
// from the slot uses (CanTakeFromSlot). Put back armed, it is disarmed (ReleaseHeldExplosive).
// HIC's TryRelease calls this on every grip release while the hand holds an explosive.
void BuildTryReturnToBackpack(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::TryReturnToBackpack), Refs);
    UEdGraphPin* Hand = G.Var(N::HandInteraction);
    UEdGraphPin* Holding = G.Out(G.Own(N::IsHoldingExplosive), N::Result);
    UEdGraphPin* AtBackpack = G.Member(Hand, Refs.Hand, TEXT("IsReachingBackpack"));
    UK2Node_CallFunction* AtSlot = G.On(Hand, Refs.Hand, TEXT("IsReachingSocket"));
    G.Link(G.Var(N::ExplosiveSlotSocketName), G.In(AtSlot, TEXT("InTogglerName")));
    G.Link(G.Var(N::ExplosiveSlotReach), G.In(AtSlot, TEXT("InRange")));
    UK2Node_IfThenElse* PutBack = G.Branch(G.And(Holding, G.Or(AtBackpack, G.Out(AtSlot, TEXT("ReturnValue")))));
    G.Then(G.Entry(), AtSlot);
    G.Then(AtSlot, PutBack);
    G.Chain(PutBack->GetThenPin(), { G.Own(N::ReleaseHeldExplosive), G.ReturnBool(true) });
    G.Exec(PutBack->GetElsePin(), G.ReturnBool(false));
}

// Set Timer by Event: runs the custom event once after Time seconds, or every Time seconds.
UK2Node_CallFunction* SetTimer(FExplosivesGraph& G, FName Event, const FString& Time, bool bLooping)
{
    UK2Node_CallFunction* Timer = G.Library(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimerDelegate"));
    UK2Node_CreateDelegate* Delegate = G.Nodes().Delegate(Event);
    G.Link(Delegate->GetDelegateOutPin(), G.In(Timer, TEXT("Delegate")));
    G.SetDefault(Timer, TEXT("Time"), Time);
    G.SetDefault(Timer, TEXT("bLooping"), bLooping ? TEXT("true") : TEXT("false"));
    return Timer;
}

// A disarm animation that still plays ends first. Grenade: the two arm sounds and a looping
// 0.4 s timer that runs FuseBeep. Mine: its arm sound.
void BuildArm(FExplosivesGraph& G, UEdGraphPin* From)
{
    const FExplosivesRefs& Refs = G.Refs;
    UK2Node_CallFunction* EndDisarm = G.Own(N::EndDisarmAnimation);
    UEdGraphPin* HeldCategory = G.Out(G.Own(N::GetHeldExplosiveCategory), N::Result);
    UK2Node_IfThenElse* IsGrenade = G.Branch(G.IsCategory(HeldCategory, Category::HandheldGrenade));
    UK2Node_CallFunction* Timer = SetTimer(G, N::FuseBeep, TEXT("0.4"), true);
    UK2Node_VariableSet* Store = G.Set(N::FuseBeepTimer, G.ReturnValue(Timer));
    G.Chain(From, { EndDisarm, IsGrenade });
    G.Chain(IsGrenade->GetThenPin(), { SoundAtHeldMesh(G, Refs.StrikerSound), SoundAtHeldMesh(G, Refs.GrenadeFoleySound), Timer, Store });
    G.Exec(IsGrenade->GetElsePin(), SoundAtHeldMesh(G, Refs.MineFoleySound));
}

// The fuse beep stops. A grenade then plays its arm animation once more: the game has no disarm
// animation, and the right hand plays the arm animation for a disarm too. While
// bHeldExplosiveDisarming is set, the hand interaction picks the pose GrenadeDisarm, which plays
// CHA_Hand_GrenadeArm_Left from the start. EndDisarmAnimation clears it when the animation ends.
// A mine has no hand animation.
void BuildDisarm(FExplosivesGraph& G, UEdGraphPin* From)
{
    UK2Node_CallFunction* Clear = G.Library(UKismetSystemLibrary::StaticClass(), TEXT("K2_ClearAndInvalidateTimerHandle"));
    G.Link(G.Var(N::FuseBeepTimer), G.In(Clear, TEXT("Handle")));
    UEdGraphPin* HeldCategory = G.Out(G.Own(N::GetHeldExplosiveCategory), N::Result);
    UK2Node_IfThenElse* IsGrenade = G.Branch(G.IsCategory(HeldCategory, Category::HandheldGrenade));
    UK2Node_VariableSet* StartAnimation = G.Set(N::bHeldExplosiveDisarming, nullptr);
    G.SetDefault(StartAnimation, N::bHeldExplosiveDisarming, TEXT("true"));
    const FString Length = FString::SanitizeFloat(G.Refs.ArmAnimation->GetPlayLength());
    UK2Node_CallFunction* Timer = SetTimer(G, N::EndDisarmAnimation, Length, false);
    UK2Node_VariableSet* Store = G.Set(N::DisarmAnimationTimer, G.ReturnValue(Timer));
    G.Chain(From, { Clear, IsGrenade });
    G.Chain(IsGrenade->GetThenPin(), { StartAnimation, Timer, Store });
}

// Nothing happens when the value does not change, or when arming with nothing in the hand.
void BuildSetHeldExplosiveArmed(FMenuGenBlueprint& BP, const FExplosivesRefs& Refs)
{
    FExplosivesGraph G(FunctionGraph(BP, N::SetHeldExplosiveArmed), Refs);
    UEdGraphPin* Armed = G.Input(N::bArmed);
    UEdGraphPin* Unchanged = G.BoolEquals(Armed, G.Var(N::bHeldExplosiveArmed));
    UEdGraphPin* NothingToArm = G.And(Armed, G.Not(G.Out(G.Own(N::IsHoldingExplosive), N::Result)));
    UK2Node_IfThenElse* Skip = G.Branch(G.Or(Unchanged, NothingToArm));
    UK2Node_VariableSet* Store = G.Set(N::bHeldExplosiveArmed, Armed);
    UK2Node_IfThenElse* Arming = G.Branch(Armed);
    G.Then(G.Entry(), Skip);
    G.Chain(Skip->GetElsePin(), { Store, Arming });
    BuildArm(G, Arming->GetThenPin());
    BuildDisarm(G, Arming->GetElsePin());
}
} // namespace

UK2Node_CallFunction* ExplosivesHandlerBuild::SoundAtHeldMesh(FExplosivesGraph& G, USoundBase* Sound)
{
    UK2Node_CallFunction* Node = G.Library(UGameplayStatics::StaticClass(), TEXT("SpawnSoundAttached"));
    G.SetObject(Node, TEXT("Sound"), Sound);
    G.Link(G.Var(N::HeldExplosiveMesh), G.In(Node, TEXT("AttachToComponent")));
    return Node;
}

void ExplosivesHandlerBuild::BuildHeldFunctions(FMenuGenBlueprint& Blueprint, const FExplosivesRefs& Refs)
{
    BuildShowHeldExplosiveMesh(Blueprint, Refs);
    BuildReleaseHeldExplosive(Blueprint, Refs);
    BuildTryReturnToBackpack(Blueprint, Refs);
    BuildSetHeldExplosiveArmed(Blueprint, Refs);
}
