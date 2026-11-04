#include "WorldUiGen.h"

#include "AssetGen/AssetGenAsset.h"
#include "AssetGen/AssetGenContext.h"
#include "AssetGen/AssetGenMaterial.h"
#include "AssetGenLog.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"

namespace WorldUiGenPaths
{
constexpr const TCHAR* Material = TEXT("/Game/Mods/UI/WorldUi/MAT_PP_WorldUiPanel");
// Only the default of the texture parameter; the plugin sets the widget's render target.
constexpr const TCHAR* DefaultTexture = TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture");
} // namespace WorldUiGenPaths

namespace
{
using namespace AssetGenMaterial;

// Intersects the eye ray through this pixel with the panel. PanelAxisX and PanelAxisY run from the
// panel's centre to its right and top edge. Returns (u, v, inside, distance); inside is 0 off the
// panel, behind the eye, or where the scene is closer than the panel by more than DepthBias (cm).
//
// After DLSS this pass runs at output resolution, while the view's SvPosition transforms describe
// the render resolution, so the WorldPosition node gives the wrong ray. ViewportUV is measured in
// the pass's own output viewport, and ScreenToWorld does not depend on resolution. It maps
// (ScreenPos * Depth, Depth, 1) to a world point, so (ScreenPos, 1, 0) gives the ray per unit of
// view depth. The view matrices carry the upscaler's sub-pixel jitter; JitterScale (1) removes it.
constexpr const TCHAR* WorldUiGenRayCode = TEXT(R"(
float2 ScreenPos = ViewportUV * float2(2, -2) + float2(-1, 1);
ScreenPos += ResolvedView.TemporalAAJitter.xy * JitterScale;
float3 Ray = mul(float4(ScreenPos, 1, 0), ResolvedView.ScreenToWorld).xyz;
float RayLength = length(Ray);
float3 Dir = Ray / max(RayLength, 0.0001);
float SceneDistance = SceneDepth * RayLength;
float3 N = cross(AxisX.xyz, AxisY.xyz);
float Facing = dot(Dir, N);
if (abs(Facing) < 0.000001) return float4(0, 0, 0, 0);
float T = dot(Origin.xyz - CameraPos, N) / Facing;
if (T <= 0 || T > SceneDistance + DepthBias) return float4(0, 0, 0, 0);
float3 Hit = CameraPos + Dir * T - Origin.xyz;
float U = dot(Hit, AxisX.xyz) / dot(AxisX.xyz, AxisX.xyz);
float V = dot(Hit, AxisY.xyz) / dot(AxisY.xyz, AxisY.xyz);
if (abs(U) > 1 || abs(V) > 1) return float4(0, 0, 0, 0);
return float4(0.5 + 0.5 * U, 0.5 - 0.5 * V, 1, T);
)");

UMaterial* WorldUiNewMaterial(const FString& PackagePath)
{
    UPackage* Package = AssetGenAsset::NewPackage(PackagePath);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(PackagePath));
    auto* Material = NewObject<UMaterial>(Package, *AssetGenAsset::NameOf(PackagePath), RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_PostProcess;
    Material->BlendableLocation = BL_AfterTonemapping;
    return Material;
}

void WorldUiAddInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* Expression)
{
    FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
    Input.InputName = Name;
    Input.Input.Connect(0, Expression);
}

UMaterialExpressionVectorParameter* WorldUiVector(UMaterial* Material, FName Name, int32 X, int32 Y)
{
    return Color(Material, Name, FLinearColor(0.f, 0.f, 0.f, 0.f), X, Y);
}

UMaterialExpressionComponentMask* WorldUiMask(UMaterial* Material, UMaterialExpression* Input, bool R, bool G, bool B, int32 X, int32 Y)
{
    auto* Expression = Add<UMaterialExpressionComponentMask>(Material, X, Y);
    Expression->Input.Connect(0, Input);
    Expression->R = R;
    Expression->G = G;
    Expression->B = B;
    Expression->A = false;
    return Expression;
}

// The engine exports neither UMaterialExpressionSceneTexture's nor UMaterialExpressionScreenPosition's
// StaticClass, so these nodes are made from their class found by name.
UMaterialExpression* WorldUiNewByName(UMaterial* Material, const TCHAR* ClassName, int32 X, int32 Y)
{
    UClass* Class = FindObject<UClass>(ANY_PACKAGE, ClassName);
    if (Class == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Class %s not found"), ClassName);
        return nullptr;
    }
    auto* Expression = NewObject<UMaterialExpression>(Material, Class);
    Expression->MaterialExpressionEditorX = X;
    Expression->MaterialExpressionEditorY = Y;
    Material->Expressions.Add(Expression);
    return Expression;
}

UMaterialExpressionSceneTexture* WorldUiSceneTexture(UMaterial* Material, ESceneTextureId Id, int32 X, int32 Y)
{
    auto* Scene = static_cast<UMaterialExpressionSceneTexture*>(WorldUiNewByName(Material, TEXT("MaterialExpressionSceneTexture"), X, Y));
    if (Scene != nullptr) Scene->SceneTextureId = Id;
    return Scene;
}

// The ray test as a Custom node, fed by the camera, the pixel's viewport UV, the scene depth and
// the plane parameters.
UMaterialExpressionCustom* WorldUiRayTest(UMaterial* Material)
{
    UMaterialExpression* ScreenPosition = WorldUiNewByName(Material, TEXT("MaterialExpressionScreenPosition"), -1500, -100);
    UMaterialExpressionSceneTexture* Depth = WorldUiSceneTexture(Material, PPI_SceneDepth, -1500, 0);
    if (ScreenPosition == nullptr || Depth == nullptr) return nullptr;

    auto* Custom = Add<UMaterialExpressionCustom>(Material, -900, 0);
    Custom->Description = TEXT("WorldUiPanelRay");
    Custom->OutputType = CMOT_Float4;
    Custom->Code = WorldUiGenRayCode;
    Custom->Inputs.Reset();
    WorldUiAddInput(Custom, TEXT("CameraPos"), Add<UMaterialExpressionCameraPositionWS>(Material, -1300, -200));
    WorldUiAddInput(Custom, TEXT("ViewportUV"), ScreenPosition);
    WorldUiAddInput(Custom, TEXT("SceneDepth"), WorldUiMask(Material, Depth, true, false, false, -1300, 0));
    WorldUiAddInput(Custom, TEXT("Origin"), WorldUiVector(Material, TEXT("PanelOrigin"), -1300, 100));
    WorldUiAddInput(Custom, TEXT("AxisX"), WorldUiVector(Material, TEXT("PanelAxisX"), -1300, 300));
    WorldUiAddInput(Custom, TEXT("AxisY"), WorldUiVector(Material, TEXT("PanelAxisY"), -1300, 500));
    WorldUiAddInput(Custom, TEXT("DepthBias"), Scalar(Material, TEXT("DepthBias"), 1.0f, -1300, 700));
    WorldUiAddInput(Custom, TEXT("JitterScale"), Scalar(Material, TEXT("JitterScale"), 1.0f, -1300, 800));
    return Custom;
}

// The panel's colour in the encoding of the image after tonemapping. The widget's render target
// is sampled as linear colour, so PanelGamma (1/2.2) encodes it again.
UMaterialExpression* WorldUiPanelColor(UMaterial* Material, UMaterialExpressionTextureSampleParameter2D* PanelSample)
{
    auto* Encoded = Add<UMaterialExpressionPower>(Material, -300, -100);
    Encoded->Base.Connect(OutRGB, PanelSample);
    Encoded->Exponent.Connect(0, Scalar(Material, TEXT("PanelGamma"), 1.0f / 2.2f, -500, -50));
    return Multiply(Material, Encoded, 0, Scalar(Material, TEXT("PanelBrightness"), 1.0f, -300, 50), 0, -100, -100);
}

// The panel's alpha times "inside" times Opacity. Opacity is 0 until the plugin shows the panel.
UMaterialExpression* WorldUiPanelAlpha(UMaterial* Material, UMaterialExpressionTextureSampleParameter2D* PanelSample, UMaterialExpressionCustom* Ray)
{
    UMaterialExpression* Inside = WorldUiMask(Material, Ray, false, false, true, -500, 300);
    UMaterialExpression* Covered = Multiply(Material, PanelSample, OutA, Inside, 0, -300, 300);
    return Multiply(Material, Covered, 0, Scalar(Material, TEXT("Opacity"), 0.0f, -300, 450), 0, -100, 300);
}

UMaterial* WorldUiPanelMaterial(const FAssetGenContext& Context)
{
    if (AssetGenAsset::Exists(WorldUiGenPaths::Material) && !Context.bOverwrite)
    {
        return AssetGenAsset::LoadExisting<UMaterial>(WorldUiGenPaths::Material);
    }
    auto* DefaultTexture = LoadObject<UTexture2D>(nullptr, WorldUiGenPaths::DefaultTexture);
    if (DefaultTexture == nullptr)
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot load %s"), WorldUiGenPaths::DefaultTexture);
        return nullptr;
    }
    UMaterial* Material = WorldUiNewMaterial(WorldUiGenPaths::Material);
    UMaterialExpressionCustom* Ray = WorldUiRayTest(Material);
    if (Ray == nullptr) return nullptr;
    auto* PanelSample = SampleParameter(Material, TEXT("PanelTexture"), DefaultTexture, -600, -100);
    PanelSample->Coordinates.Connect(0, WorldUiMask(Material, Ray, true, true, false, -750, -100));

    UMaterialExpressionSceneTexture* Scene = WorldUiSceneTexture(Material, PPI_PostProcessInput0, -300, -300);
    if (Scene == nullptr) return nullptr;
    auto* Blend = Add<UMaterialExpressionLinearInterpolate>(Material, 100, 0);
    Blend->A.Connect(0, WorldUiMask(Material, Scene, true, true, true, -100, -300));
    Blend->B.Connect(0, WorldUiPanelColor(Material, PanelSample));
    Blend->Alpha.Connect(0, WorldUiPanelAlpha(Material, PanelSample, Ray));
    Material->EmissiveColor.Connect(0, Blend);
    return Save(Material, { AssetGen::ModChunk }) ? Material : nullptr;
}
} // namespace

bool WorldUiGen::Generate(const FAssetGenContext& Context)
{
    return WorldUiPanelMaterial(Context) != nullptr;
}
