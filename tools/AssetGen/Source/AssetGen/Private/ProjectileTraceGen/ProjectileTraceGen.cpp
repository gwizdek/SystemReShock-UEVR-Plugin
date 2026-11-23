#include "ProjectileTraceGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGen/AssetGenMaterial.h"
#include "AssetGenLog.h"
#include "Engine/VolumeTexture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionDynamicParameter.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTime.h"
#include "VolumetricNoiseStandIn.h"

namespace
{
using namespace AssetGenMaterial;

constexpr const TCHAR* MaterialPath = TEXT("/Game/Mods/VFX/M_ProjectileTrace");

const FName SharpnessParameter(TEXT("Sharpness"));

// The noise settings come from the particle's dynamic material parameter, which
// NS_ProjectileTrace fills from its user parameters NoiseTiling, NoisePan, NoiseStrength and
// NoiseContrast:
// x tiling (repeats along the ribbon), y pan (texture widths per second along the ribbon),
// z strength (0 no noise, 1 full), w contrast (exponent on the noise; higher, darker gaps).
constexpr int32 NoiseTilingOutput = 0;
constexpr int32 NoisePanOutput = 1;
constexpr int32 NoiseStrengthOutput = 2;
constexpr int32 NoiseContrastOutput = 3;
// Used where no particle data is bound, for example in the editor's material preview. A look
// tuned in the headset next to the laser; in the game the NS user parameters' defaults apply.
const FLinearColor NoiseDefaults(23.7f, 0.23f, 1.f, 0.63f);

// The noise also moves through the texture's depth at this part of the pan speed, so the pattern
// changes as it flows.
constexpr float EvolvePart = 0.2f;

// U runs from 0 at the hand to 1 at the hit (ribbon UV mode Scaled Uniformly). The ribbon
// fades in over the first 1/40 of its length, so it does not start inside the hand.
constexpr float FadeInScale = 40.f;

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

UMaterialExpressionDynamicParameter* MakeNoiseSettings(UMaterial* Material)
{
    auto* Settings = Add<UMaterialExpressionDynamicParameter>(Material, -1900, 300);
    Settings->ParamNames = { TEXT("NoiseTiling"), TEXT("NoisePan"), TEXT("NoiseStrength"), TEXT("NoiseContrast") };
    Settings->DefaultValue = NoiseDefaults;
    return Settings;
}

// The coordinate in the 3D noise, like the laser's: U × tiling − Time × pan flows the noise from
// the hand towards the hit, V runs across the ribbon, and Time × pan × EvolvePart moves through
// the texture's depth.
UMaterialExpression* MakeNoiseCoordinate(UMaterial* Material, UMaterialExpression* UV, UMaterialExpression* Settings)
{
    auto* Time = Add<UMaterialExpressionTime>(Material, -1700, 300);
    auto* U = Mask(Material, UV, 0, true, false, false, -1700, 150);
    auto* TiledU = Multiply(Material, U, 0, Settings, NoiseTilingOutput, -1500, 150);
    auto* PanOffset = Multiply(Material, Time, 0, Settings, NoisePanOutput, -1500, 300);
    auto* FlowU = Add<UMaterialExpressionSubtract>(Material, -1350, 150);
    FlowU->A.Connect(0, TiledU);
    FlowU->B.Connect(0, PanOffset);
    auto* V = Mask(Material, UV, 0, false, true, false, -1500, 230);
    auto* Depth = MultiplyConst(Material, PanOffset, 0, EvolvePart, -1350, 420);
    auto* UVPart = Add<UMaterialExpressionAppendVector>(Material, -1200, 180);
    UVPart->A.Connect(0, FlowU);
    UVPart->B.Connect(0, V);
    auto* Coordinate = Add<UMaterialExpressionAppendVector>(Material, -1050, 250);
    Coordinate->A.Connect(0, UVPart);
    Coordinate->B.Connect(0, Depth);
    return Coordinate;
}

// lerp(1, noise ^ contrast, strength): strength 0 leaves the ribbon even, 1 applies the full noise.
// The contrast exponent pushes the noise's middle values down, which makes dark gaps that stay
// visible on a ribbon bright enough to clip.
UMaterialExpression* MakeShimmer(UMaterial* Material, UMaterialExpression* UV, UVolumeTexture* Noise)
{
    UMaterialExpressionDynamicParameter* Settings = MakeNoiseSettings(Material);
    auto* Sample = Add<UMaterialExpressionTextureSample>(Material, -900, 250);
    Sample->Texture = Noise;
    Sample->SamplerType = SAMPLERTYPE_Grayscale;
    Sample->Coordinates.Connect(0, MakeNoiseCoordinate(Material, UV, Settings));
    auto* Contrasted = Add<UMaterialExpressionPower>(Material, -750, 250);
    Contrasted->Base.Connect(OutR, Sample);
    Contrasted->Exponent.Connect(NoiseContrastOutput, Settings);
    auto* Shimmer = Add<UMaterialExpressionLinearInterpolate>(Material, -600, 300);
    Shimmer->ConstA = 1.f;
    Shimmer->B.Connect(0, Contrasted);
    Shimmer->Alpha.Connect(NoiseStrengthOutput, Settings);
    return Shimmer;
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

bool Build(UMaterial* Material, UVolumeTexture* Noise)
{
    auto* UV = Add<UMaterialExpressionTextureCoordinate>(Material, -1900, -200);
    UMaterialExpression* Fade = MakeFadeIn(Material, UV);
    UMaterialExpression* Core = MakeCore(Material, UV);
    UMaterialExpression* Shimmer = MakeShimmer(Material, UV, Noise);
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
    // A thin line far away covers a pixel in one frame and misses it in the next; this keeps TAA
    // and DLSS from smearing it over time. The emitter also keeps it at least about two render
    // pixels wide (vr_projectile_trace.hpp).
    Material->bEnableResponsiveAA = true;
    return Material;
}
} // namespace

bool ProjectileTraceGen::Generate(const FAssetGenContext& Context)
{
    UVolumeTexture* Noise = VolumetricNoiseStandIn::Make(Context.bOverwrite);
    if (Noise == nullptr) return false;
    if (AssetGenAsset::Exists(MaterialPath) && !Context.bOverwrite)
    {
        return AssetGenAsset::LoadExisting<UMaterial>(MaterialPath) != nullptr;
    }
    UMaterial* Material = NewTraceMaterial();
    if (!Build(Material, Noise)) return false;
    UE_LOG(LogAssetGen, Display, TEXT("Made %s"), MaterialPath);
    return Save(Material, { AssetGen::ModChunk });
}
