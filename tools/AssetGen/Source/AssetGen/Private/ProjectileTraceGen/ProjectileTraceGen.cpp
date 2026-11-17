#include "ProjectileTraceGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGen/AssetGenMaterial.h"
#include "AssetGenLog.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionWorldPosition.h"

namespace
{
using namespace AssetGenMaterial;

constexpr const TCHAR* MaterialPath = TEXT("/Game/Mods/VFX/M_ProjectileTrace");

const FName SharpnessParameter(TEXT("Sharpness"));

// U runs from 0 at the hand to 1 at the hit (ribbon UV mode Scaled Uniformly). The ribbon
// fades in over the first 1/40 of its length, so it does not start inside the hand.
constexpr float FadeInScale = 40.f;

// The noise moves up through the world at this speed (units per second), for the shimmer.
const FLinearColor ShimmerDrift(0.f, 0.f, 20.f);

UMaterialExpressionComponentMask* Mask(UMaterial* Material, UMaterialExpression* Input, int32 Output, bool R, bool G, bool B, int32 X, int32 Y)
{
    auto* Expression = Add<UMaterialExpressionComponentMask>(Material, X, Y);
    Expression->Input.Connect(Output, Input);
    Expression->R = R;
    Expression->G = G;
    Expression->B = B;
    return Expression;
}

// saturate(U * FadeInScale)
UMaterialExpression* MakeFadeIn(UMaterial* Material, UMaterialExpression* UV)
{
    auto* U = Mask(Material, UV, 0, true, false, false, -1700, -300);
    auto* Scaled = MultiplyConst(Material, U, 0, FadeInScale, -1500, -300);
    auto* Fade = Add<UMaterialExpressionSaturate>(Material, -1300, -300);
    Fade->Input.Connect(0, Scaled);
    return Fade;
}

// (1 - |V * 2 - 1|) ^ Sharpness: 1 on the ribbon's centre line, falling to 0 at its edges.
UMaterialExpression* MakeCore(UMaterial* Material, UMaterialExpression* UV)
{
    auto* V = Mask(Material, UV, 0, false, true, false, -1700, -100);
    auto* Doubled = MultiplyConst(Material, V, 0, 2.f, -1500, -100);
    auto* Centred = Add<UMaterialExpressionSubtract>(Material, -1350, -100);
    Centred->A.Connect(0, Doubled);
    Centred->ConstB = 1.f;
    auto* Distance = Add<UMaterialExpressionAbs>(Material, -1200, -100);
    Distance->Input.Connect(0, Centred);
    auto* Ramp = Add<UMaterialExpressionOneMinus>(Material, -1050, -100);
    Ramp->Input.Connect(0, Distance);
    auto* Sharpness = Scalar(Material, SharpnessParameter, 3.f, -1100, 20);
    auto* Core = Add<UMaterialExpressionPower>(Material, -850, -100);
    Core->Base.Connect(0, Ramp);
    Core->Exponent.Connect(0, Sharpness);
    return Core;
}

// Noise at the world position, drifting up over time, between 0.7 and 1.
UMaterialExpression* MakeShimmer(UMaterial* Material)
{
    auto* World = Add<UMaterialExpressionWorldPosition>(Material, -1700, 150);
    auto* Time = Add<UMaterialExpressionTime>(Material, -1700, 260);
    auto* Drift = Add<UMaterialExpressionConstant3Vector>(Material, -1700, 340);
    Drift->Constant = ShimmerDrift;
    auto* Offset = Multiply(Material, Time, 0, Drift, 0, -1500, 280);
    auto* Position = Add<UMaterialExpressionAdd>(Material, -1350, 180);
    Position->A.Connect(0, World);
    Position->B.Connect(0, Offset);
    auto* Noise = Add<UMaterialExpressionNoise>(Material, -1200, 180);
    Noise->Position.Connect(0, Position);
    Noise->Scale = 0.05f;
    Noise->Levels = 2;
    Noise->OutputMin = 0.7f;
    Noise->OutputMax = 1.f;
    return Noise;
}

// The particle colour times its alpha. The plugin sets the colour with the brightness already in
// it, so the values go above 1.
UMaterialExpression* MakeColor(UMaterial* Material)
{
    UMaterialExpression* Particle = AddByName(Material, TEXT("MaterialExpressionParticleColor"), -1700, 520);
    if (Particle == nullptr) return nullptr;
    auto* ParticleRgb = Mask(Material, Particle, OutRGB, true, true, true, -1500, 520);
    return Multiply(Material, ParticleRgb, 0, Particle, OutA, -1350, 540);
}

bool Build(UMaterial* Material)
{
    auto* UV = Add<UMaterialExpressionTextureCoordinate>(Material, -1900, -200);
    UMaterialExpression* Fade = MakeFadeIn(Material, UV);
    UMaterialExpression* Core = MakeCore(Material, UV);
    UMaterialExpression* Shimmer = MakeShimmer(Material);
    UMaterialExpression* Color = MakeColor(Material);
    if (Color == nullptr) return false;

    auto* Shape = Multiply(Material, Core, 0, Fade, 0, -650, -150);
    auto* Shimmering = Multiply(Material, Shape, 0, Shimmer, 0, -500, 0);
    auto* Emissive = Multiply(Material, Shimmering, 0, Color, 0, -300, 150);
    Material->EmissiveColor.Connect(0, Emissive);
    return true;
}

UMaterial* NewTraceMaterial()
{
    UPackage* Package = AssetGenAsset::NewPackage(MaterialPath);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(MaterialPath));
    auto* Material = NewObject<UMaterial>(Package, *AssetGenAsset::NameOf(MaterialPath), RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_Surface;
    Material->BlendMode = BLEND_Additive;
    Material->SetShadingModel(MSM_Unlit);
    Material->TwoSided = true;
    // Without the usage flag the cooked game has no ribbon shaders for it and draws the
    // default material instead.
    Material->bUsedWithNiagaraRibbons = true;
    return Material;
}
} // namespace

bool ProjectileTraceGen::Generate(const FAssetGenContext& Context)
{
    if (AssetGenAsset::Exists(MaterialPath) && !Context.bOverwrite)
    {
        return AssetGenAsset::LoadExisting<UMaterial>(MaterialPath) != nullptr;
    }
    UMaterial* Material = NewTraceMaterial();
    if (!Build(Material)) return false;
    UE_LOG(LogAssetGen, Display, TEXT("Made %s"), MaterialPath);
    return Save(Material, { AssetGen::ModChunk });
}
