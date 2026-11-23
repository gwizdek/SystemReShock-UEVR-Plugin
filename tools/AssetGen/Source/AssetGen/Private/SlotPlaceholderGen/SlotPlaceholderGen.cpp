#include "SlotPlaceholderGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGen/AssetGenMaterial.h"
#include "AssetGenLog.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"

namespace SlotPlaceholderGenPaths
{
constexpr const TCHAR* GameMaterial = TEXT("/Game/Cyberspace/Pickups/Assets/IntegrityRestorative/M_Pickup_Restoratives_Depth");
constexpr const TCHAR* Instance = TEXT("/Game/Mods/VRBody/Materials/MI_ExplosiveSlotPlaceholder");
} // namespace SlotPlaceholderGenPaths

namespace
{
using namespace AssetGenMaterial;

const FName GlowColorParameter(TEXT("Glow_Color"));
// The game material's own value, a bright green.
const FLinearColor DefaultRestorativesGlow(0.f, 4.f, 0.f, 1.f);
// The blue of the decoy pickup's glow (Glow_Color (0, 0.515, 4) of M_Pickup_Decoy_Depth) at
// 0.5 %: the grenade's rings and edges glow, and its faces stay see-through. Tuned in the game.
const FLinearColor PlaceholderGlow(0.f, 0.00257f, 0.02f, 1.f);

// A stand-in for the game's material at the game's path, with its settings (additive, unlit,
// usable on skeletal meshes) and the parameter the instance overrides, so the instance can be
// made and cooked. Chunk 0, so it is never shipped.
UMaterial* MakeRestorativesStandIn(const FAssetGenContext& Context)
{
    const FString Path = SlotPlaceholderGenPaths::GameMaterial;
    if (AssetGenAsset::Exists(Path) && !Context.bOverwrite) return AssetGenAsset::LoadExisting<UMaterial>(Path);

    UPackage* Package = AssetGenAsset::NewPackage(Path);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(Path));
    auto* Material = NewObject<UMaterial>(Package, *AssetGenAsset::NameOf(Path), RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_Surface;
    Material->BlendMode = BLEND_Additive;
    Material->SetShadingModel(MSM_Unlit);
    Material->bUsedWithSkeletalMesh = true;
    auto* Glow = Color(Material, GlowColorParameter, DefaultRestorativesGlow, -300, 0);
    Material->EmissiveColor.Connect(0, Glow);
    return Save(Material, {}) ? Material : nullptr;
}

UMaterialInstanceConstant* MakePlaceholderInstance(const FAssetGenContext& Context, UMaterial* Parent)
{
    const FString Path = SlotPlaceholderGenPaths::Instance;
    if (AssetGenAsset::Exists(Path) && !Context.bOverwrite) return AssetGenAsset::LoadExisting<UMaterialInstanceConstant>(Path);

    UPackage* Package = AssetGenAsset::NewPackage(Path);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(Path));
    auto* Instance = NewObject<UMaterialInstanceConstant>(Package, *AssetGenAsset::NameOf(Path), RF_Public | RF_Standalone);
    Instance->SetParentEditorOnly(Parent);
    Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(GlowColorParameter), PlaceholderGlow);
    Instance->PreEditChange(nullptr);
    Instance->PostEditChange();
    UE_LOG(LogAssetGen, Display, TEXT("Made %s"), *Path);
    return AssetGenAsset::Save(Instance, { AssetGen::ModChunk }) ? Instance : nullptr;
}
} // namespace

bool SlotPlaceholderGen::Generate(const FAssetGenContext& Context)
{
    UMaterial* StandIn = MakeRestorativesStandIn(Context);
    return StandIn != nullptr && MakePlaceholderInstance(Context, StandIn) != nullptr;
}
