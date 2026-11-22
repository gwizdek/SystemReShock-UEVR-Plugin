#pragma once

#include "CoreMinimal.h"

class UAnimSequence;
class USoundBase;

// Package paths of the component and of everything its graphs refer to.
namespace ExplosivesHandlerPaths
{
constexpr const TCHAR* Handler = TEXT("/Game/Mods/VRBody/_BP_ExplosivesHandlerComponent");
constexpr const TCHAR* VRBody = TEXT("/Game/Mods/VRBody/_BP_VRBody");
constexpr const TCHAR* Hand = TEXT("/Game/Mods/VRBody/_BP_HandInteractionComponent");
constexpr const TCHAR* VRWeapon = TEXT("/Game/Mods/VRBody/Interfaces/_BI_VRWeapon");
constexpr const TCHAR* Category = TEXT("/Game/Mods/VRBody/Enums/_ENUM_ItemCategory");
constexpr const TCHAR* Pawn = TEXT("/Game/Blueprints/Characters/Hacker/PAWN_Hacker_Implant");
constexpr const TCHAR* Explosive = TEXT("/Game/Blueprints/Inventory/Items/Weapons/ITEM_HandheldExplosive_Base");
constexpr const TCHAR* MineManager = TEXT("/Game/Blueprints/Inventory/Items/Weapons/WEAPON_ProximityMineManager");
constexpr const TCHAR* StrikerSound = TEXT("/Game/Sound/Weapon/Grenade/Weapon_Grenade_Shared_Initiate_Striker_Cue");
constexpr const TCHAR* GrenadeFoleySound = TEXT("/Game/Sound/Player/Foley/Grenade/Player_Foley_Grenade_Initiate_Cue");
constexpr const TCHAR* MineFoleySound = TEXT("/Game/Sound/Player/Foley/Pipe/Player_Foley_Pipe_ReadySwing_Cue");
constexpr const TCHAR* BeepSound = TEXT("/Game/Sound/Weapon/Grenade/Weapon_Grenade_Shared_CountDown_Cue");
// The left hand's grenade arm animation (the ArmAnimation generator). Its length is how long the
// disarm plays it.
constexpr const TCHAR* ArmAnimation = TEXT("/Game/Mods/VRBody/HandAnimations/CHA_Hand_GrenadeArm_Left");
} // namespace ExplosivesHandlerPaths

// Values of _ENUM_ItemCategory that the graphs set and compare with.
namespace ExplosivesItemCategory
{
constexpr int64 None = 0;
constexpr int64 HandheldGrenade = 3;
constexpr int64 HandheldProximityMine = 4;
} // namespace ExplosivesItemCategory

// The classes, the enum and the sounds that the generated graphs use, loaded once.
struct FExplosivesRefs
{
    UClass* VRBody = nullptr;
    UClass* Hand = nullptr;
    UClass* VRWeapon = nullptr;
    UClass* Pawn = nullptr;
    UClass* Explosive = nullptr;
    UClass* MineManager = nullptr;
    UEnum* Category = nullptr;
    USoundBase* StrikerSound = nullptr;
    USoundBase* GrenadeFoleySound = nullptr;
    USoundBase* MineFoleySound = nullptr;
    USoundBase* BeepSound = nullptr;
    UAnimSequence* ArmAnimation = nullptr;

    // Loads everything and checks the enum entries. Logs each missing asset.
    bool Load();
};
