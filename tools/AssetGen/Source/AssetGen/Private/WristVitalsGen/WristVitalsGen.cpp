#include "WristVitalsGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGen/AssetGenMaterial.h"
#include "AssetGenLog.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"

namespace WristVitalsGenPaths
{
constexpr const TCHAR* HealthTexture = TEXT("/Game/Mods/UI/WristVitals/T_WristVitalsHealth");
constexpr const TCHAR* EnergyTexture = TEXT("/Game/Mods/UI/WristVitals/T_WristVitalsEnergy");
constexpr const TCHAR* Material = TEXT("/Game/Mods/UI/WristVitals/MAT_WristVitals");
// The Radial style's flipbooks. The material shows the Worm style's; the plugin swaps in these
// when the player picks Radial.
constexpr const TCHAR* RadialHealthTexture = TEXT("/Game/Mods/UI/WristVitals/T_WristVitalsRadialHealth");
constexpr const TCHAR* RadialEnergyTexture = TEXT("/Game/Mods/UI/WristVitals/T_WristVitalsRadialEnergy");
// Rendered from wrist_vitals.svg and wrist_vitals_radial.svg by render_wrist_vitals.py, next to them.
constexpr const TCHAR* HealthSource = TEXT("Resources/WristVitals/T_WristVitalsHealth.png");
constexpr const TCHAR* EnergySource = TEXT("Resources/WristVitals/T_WristVitalsEnergy.png");
constexpr const TCHAR* RadialHealthSource = TEXT("Resources/WristVitals/T_WristVitalsRadialHealth.png");
constexpr const TCHAR* RadialEnergySource = TEXT("Resources/WristVitals/T_WristVitalsRadialEnergy.png");
// Only the default of the centre flipbook; the plugin sets the game's own.
constexpr const TCHAR* BlackTexture = TEXT("/Engine/EngineResources/Black.Black");
} // namespace WristVitalsGenPaths

namespace
{
using namespace AssetGenMaterial;

// Each ring flipbook is a 5 x 5 atlas; frame k (0..24) is cell (k % 5, k / 5) and shows 24 - k
// lit segments. RGB is premultiplied over black and A is coverage, so health is drawn over
// energy, and both over the centre flipbook.
//
// The centre flipbook is the one the game plays on the reader's screen (its logo, or the
// incoming message), drawn in the inner ring's hole: CentreSize of the panel, keeping the cell's
// aspect. Its frame follows the game's ShockFlipbookFunction: the phase runs at CentreSpeed
// loops per second from CentreStartTime, and the cells are counted row by row. Its coverage is
// its brightest channel, so its black background stays clear.
//
// The result is the colour in RGB and the coverage in A.
constexpr const TCHAR* WristVitalsCode = TEXT(R"(
float2 uv = saturate(UV);
float hf = clamp(round(HealthFrame), 0, 24);
float ef = clamp(round(EnergyFrame), 0, 24);
float4 h = Texture2DSample(HealthTex, HealthTexSampler, (float2(fmod(hf, 5), floor(hf / 5)) + uv) / 5);
float4 e = Texture2DSample(EnergyTex, EnergyTexSampler, (float2(fmod(ef, 5), floor(ef / 5)) + uv) / 5);
float2 grid = max(float2(CentreColumns, CentreRows), 1);
float cells = grid.x * grid.y;
float cf = min(floor(frac(max(Time - CentreStartTime, 0) * CentreSpeed) * cells), cells - 1);
float2 cellSize = CentreSize * (CentreAspect < 1 ? float2(CentreAspect, 1) : float2(1, 1 / CentreAspect));
float2 cuv = (uv - 0.5) / cellSize + 0.5;
float inside = all(cuv >= 0) && all(cuv <= 1);
float3 c = Texture2DSample(CentreTex, CentreTexSampler, (float2(fmod(cf, grid.x), floor(cf / grid.x)) + saturate(cuv)) / grid).rgb * inside * CentreBrightness;
float ca = saturate(max(c.r, max(c.g, c.b)));
float3 rings = h.rgb + e.rgb * (1 - h.a);
float ra = h.a + e.a * (1 - h.a);
return float4((rings + c * (1 - ra)) * Brightness, ra + ca * (1 - ra));
)");

UTexture2D* WristVitalsTexture(const FAssetGenContext& Context, const TCHAR* Path, const TCHAR* Source)
{
    if (AssetGenAsset::Exists(Path) && !Context.bOverwrite) return AssetGenAsset::LoadExisting<UTexture2D>(Path);
    return MakeTexture(Path, Source, { AssetGen::ModChunk }, true);
}

void WristVitalsInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* Expression)
{
    FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
    Input.InputName = Name;
    Input.Input.Connect(0, Expression);
}

UMaterialExpression* WristVitalsTextureObject(UMaterial* Material, const TCHAR* Name, UTexture2D* Texture, int32 Y)
{
    auto* Object = static_cast<UMaterialExpressionTextureObjectParameter*>(
        AddByName(Material, TEXT("MaterialExpressionTextureObjectParameter"), -700, Y));
    if (Object == nullptr) return nullptr;
    Object->ParameterName = Name;
    Object->Texture = Texture;
    Object->SamplerType = SAMPLERTYPE_Color;
    return Object;
}

// RGB when bColor, else A.
UMaterialExpressionComponentMask* WristVitalsMask(UMaterial* Material, UMaterialExpression* Input, bool bColor, int32 Y)
{
    auto* Mask = Add<UMaterialExpressionComponentMask>(Material, -100, Y);
    Mask->Input.Connect(0, Input);
    Mask->R = bColor;
    Mask->G = bColor;
    Mask->B = bColor;
    Mask->A = !bColor;
    return Mask;
}

// The centre flipbook's inputs. Parameters: CentreTexture, CentreColumns, CentreRows,
// CentreSpeed, CentreStartTime, CentreAspect (a cell's width over its height), CentreSize and
// CentreBrightness.
bool WristVitalsCentreInputs(UMaterial* Material, UMaterialExpressionCustom* Custom, UTexture2D* Black)
{
    UMaterialExpression* Centre = WristVitalsTextureObject(Material, TEXT("CentreTexture"), Black, 700);
    if (Centre == nullptr) return false;
    WristVitalsInput(Custom, TEXT("CentreTex"), Centre);
    WristVitalsInput(Custom, TEXT("Time"), Add<UMaterialExpressionTime>(Material, -700, 850));
    WristVitalsInput(Custom, TEXT("CentreColumns"), Scalar(Material, TEXT("CentreColumns"), 1.0f, -700, 950));
    WristVitalsInput(Custom, TEXT("CentreRows"), Scalar(Material, TEXT("CentreRows"), 1.0f, -700, 1050));
    WristVitalsInput(Custom, TEXT("CentreSpeed"), Scalar(Material, TEXT("CentreSpeed"), 0.0f, -700, 1150));
    WristVitalsInput(Custom, TEXT("CentreStartTime"), Scalar(Material, TEXT("CentreStartTime"), 0.0f, -700, 1250));
    WristVitalsInput(Custom, TEXT("CentreAspect"), Scalar(Material, TEXT("CentreAspect"), 1.0f, -700, 1350));
    WristVitalsInput(Custom, TEXT("CentreSize"), Scalar(Material, TEXT("CentreSize"), 0.36f, -700, 1450));
    WristVitalsInput(Custom, TEXT("CentreBrightness"), Scalar(Material, TEXT("CentreBrightness"), 1.0f, -700, 1550));
    return true;
}

// The node that shows one frame of each ring and the centre flipbook. Ring parameters:
// HealthFrame and EnergyFrame (0..24), Brightness, and the two flipbooks HealthAtlas and
// EnergyAtlas.
UMaterialExpressionCustom* WristVitalsNode(UMaterial* Material, UTexture2D* HealthTexture, UTexture2D* EnergyTexture, UTexture2D* Black)
{
    UMaterialExpression* HealthAtlas = WristVitalsTextureObject(Material, TEXT("HealthAtlas"), HealthTexture, 0);
    UMaterialExpression* EnergyAtlas = WristVitalsTextureObject(Material, TEXT("EnergyAtlas"), EnergyTexture, 150);
    if (HealthAtlas == nullptr || EnergyAtlas == nullptr) return nullptr;

    auto* Custom = Add<UMaterialExpressionCustom>(Material, -400, 0);
    Custom->Description = TEXT("WristVitals");
    Custom->OutputType = CMOT_Float4;
    Custom->Code = WristVitalsCode;
    Custom->Inputs.Reset();
    WristVitalsInput(Custom, TEXT("UV"), Add<UMaterialExpressionTextureCoordinate>(Material, -700, 300));
    WristVitalsInput(Custom, TEXT("HealthTex"), HealthAtlas);
    WristVitalsInput(Custom, TEXT("EnergyTex"), EnergyAtlas);
    WristVitalsInput(Custom, TEXT("HealthFrame"), Scalar(Material, TEXT("HealthFrame"), 0.0f, -700, 400));
    WristVitalsInput(Custom, TEXT("EnergyFrame"), Scalar(Material, TEXT("EnergyFrame"), 0.0f, -700, 500));
    WristVitalsInput(Custom, TEXT("Brightness"), Scalar(Material, TEXT("Brightness"), 1.0f, -700, 600));
    return WristVitalsCentreInputs(Material, Custom, Black) ? Custom : nullptr;
}

// Unlit and translucent, with the opacity from the coverage. An opaque version showed
// flickering speckle over the rings in the headset.
UMaterial* WristVitalsMaterial(const FAssetGenContext& Context, UTexture2D* HealthTexture, UTexture2D* EnergyTexture)
{
    const FString Path = WristVitalsGenPaths::Material;
    if (AssetGenAsset::Exists(Path) && !Context.bOverwrite) return AssetGenAsset::LoadExisting<UMaterial>(Path);
    auto* Black = LoadObject<UTexture2D>(nullptr, WristVitalsGenPaths::BlackTexture);
    if (Black == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load %s"), WristVitalsGenPaths::BlackTexture);
        return nullptr;
    }

    UPackage* Package = AssetGenAsset::NewPackage(Path);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(Path));
    auto* Material = NewObject<UMaterial>(Package, *AssetGenAsset::NameOf(Path), RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_Surface;
    Material->BlendMode = BLEND_Translucent;
    Material->SetShadingModel(MSM_Unlit);

    UMaterialExpressionCustom* Custom = WristVitalsNode(Material, HealthTexture, EnergyTexture, Black);
    if (Custom == nullptr) return nullptr;
    Material->EmissiveColor.Connect(0, WristVitalsMask(Material, Custom, true, 0));
    Material->Opacity.Connect(0, WristVitalsMask(Material, Custom, false, 150));
    return Save(Material, { AssetGen::ModChunk }) ? Material : nullptr;
}
} // namespace

bool WristVitalsGen::Generate(const FAssetGenContext& Context)
{
    UTexture2D* HealthTexture = WristVitalsTexture(Context, WristVitalsGenPaths::HealthTexture, WristVitalsGenPaths::HealthSource);
    UTexture2D* EnergyTexture = WristVitalsTexture(Context, WristVitalsGenPaths::EnergyTexture, WristVitalsGenPaths::EnergySource);
    if (HealthTexture == nullptr || EnergyTexture == nullptr) return false;
    if (WristVitalsMaterial(Context, HealthTexture, EnergyTexture) == nullptr) return false;
    return WristVitalsTexture(Context, WristVitalsGenPaths::RadialHealthTexture, WristVitalsGenPaths::RadialHealthSource) != nullptr
        && WristVitalsTexture(Context, WristVitalsGenPaths::RadialEnergyTexture, WristVitalsGenPaths::RadialEnergySource) != nullptr;
}
