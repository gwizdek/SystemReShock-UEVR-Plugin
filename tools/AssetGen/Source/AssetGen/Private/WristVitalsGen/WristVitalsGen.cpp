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

namespace WristVitalsGenPaths
{
constexpr const TCHAR* HealthTexture = TEXT("/Game/Mods/UI/WristVitals/T_WristVitalsHealth");
constexpr const TCHAR* EnergyTexture = TEXT("/Game/Mods/UI/WristVitals/T_WristVitalsEnergy");
constexpr const TCHAR* Material = TEXT("/Game/Mods/UI/WristVitals/MAT_WristVitals");
constexpr const TCHAR* TranslucentMaterial = TEXT("/Game/Mods/UI/WristVitals/MAT_WristVitals_Translucent");
constexpr const TCHAR* AdditiveMaterial = TEXT("/Game/Mods/UI/WristVitals/MAT_WristVitals_Additive");
// Rendered from wrist_vitals.svg by render_wrist_vitals.py, next to them.
constexpr const TCHAR* HealthSource = TEXT("Resources/WristVitals/T_WristVitalsHealth.png");
constexpr const TCHAR* EnergySource = TEXT("Resources/WristVitals/T_WristVitalsEnergy.png");
} // namespace WristVitalsGenPaths

namespace
{
using namespace AssetGenMaterial;

// Each flipbook is a 5 x 5 atlas; frame k (0..24) is cell (k % 5, k / 5) and shows 24 - k lit
// segments. RGB is premultiplied over black and A is coverage, so health is drawn over energy.
// The result is the colour in RGB and the coverage of both rings in A.
constexpr const TCHAR* WristVitalsCode = TEXT(R"(
float hf = clamp(round(HealthFrame), 0, 24);
float ef = clamp(round(EnergyFrame), 0, 24);
float2 uv = saturate(UV);
float4 h = Texture2DSample(HealthTex, HealthTexSampler, (float2(fmod(hf, 5), floor(hf / 5)) + uv) / 5);
float4 e = Texture2DSample(EnergyTex, EnergyTexSampler, (float2(fmod(ef, 5), floor(ef / 5)) + uv) / 5);
return float4((h.rgb + e.rgb * (1 - h.a)) * Brightness, h.a + e.a * (1 - h.a));
)");

// The variants of the material differ only in their blend mode.
struct FWristVitalsVariant
{
    const TCHAR* Path;
    EBlendMode BlendMode;
};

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

// The node that shows one frame of each flipbook. Parameters: HealthFrame and EnergyFrame
// (0..24), Brightness, and the two flipbooks HealthAtlas and EnergyAtlas.
UMaterialExpressionCustom* WristVitalsNode(UMaterial* Material, UTexture2D* HealthTexture, UTexture2D* EnergyTexture)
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
    return Custom;
}

// Unlit. Opaque draws a black background and writes depth and motion vectors. Translucent
// takes its opacity from the rings' coverage. Additive adds the rings' light to what is behind.
UMaterial* WristVitalsMaterial(const FAssetGenContext& Context, const FWristVitalsVariant& Variant, UTexture2D* HealthTexture, UTexture2D* EnergyTexture)
{
    const FString Path = Variant.Path;
    if (AssetGenAsset::Exists(Path) && !Context.bOverwrite) return AssetGenAsset::LoadExisting<UMaterial>(Path);

    UPackage* Package = AssetGenAsset::NewPackage(Path);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(Path));
    auto* Material = NewObject<UMaterial>(Package, *AssetGenAsset::NameOf(Path), RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_Surface;
    Material->BlendMode = Variant.BlendMode;
    Material->SetShadingModel(MSM_Unlit);

    UMaterialExpressionCustom* Custom = WristVitalsNode(Material, HealthTexture, EnergyTexture);
    if (Custom == nullptr) return nullptr;
    Material->EmissiveColor.Connect(0, WristVitalsMask(Material, Custom, true, 0));
    if (Variant.BlendMode == BLEND_Translucent) Material->Opacity.Connect(0, WristVitalsMask(Material, Custom, false, 150));
    return Save(Material, { AssetGen::ModChunk }) ? Material : nullptr;
}
} // namespace

bool WristVitalsGen::Generate(const FAssetGenContext& Context)
{
    UTexture2D* HealthTexture = WristVitalsTexture(Context, WristVitalsGenPaths::HealthTexture, WristVitalsGenPaths::HealthSource);
    UTexture2D* EnergyTexture = WristVitalsTexture(Context, WristVitalsGenPaths::EnergyTexture, WristVitalsGenPaths::EnergySource);
    if (HealthTexture == nullptr || EnergyTexture == nullptr) return false;
    const FWristVitalsVariant Variants[] = {
        { WristVitalsGenPaths::Material, BLEND_Opaque },
        { WristVitalsGenPaths::TranslucentMaterial, BLEND_Translucent },
        { WristVitalsGenPaths::AdditiveMaterial, BLEND_Additive },
    };
    for (const FWristVitalsVariant& Variant : Variants)
    {
        if (WristVitalsMaterial(Context, Variant, HealthTexture, EnergyTexture) == nullptr) return false;
    }
    return true;
}
