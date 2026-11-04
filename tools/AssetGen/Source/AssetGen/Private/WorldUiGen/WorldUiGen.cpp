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
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"

namespace WorldUiGenPaths
{
constexpr const TCHAR* Material = TEXT("/Game/Mods/UI/WorldUi/MAT_PP_WorldUiLayer");
// Only the default of the texture parameters; the plugin sets the widgets' render targets.
constexpr const TCHAR* DefaultTexture = TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture");
} // namespace WorldUiGenPaths

namespace
{
using namespace AssetGenMaterial;

// The number of panels one layer draws. Must match WorldUiLayer::kSlots in the plugin.
constexpr int32 WorldUiSlots = 12;

// The eye ray of this pixel and the distance to the scene along it.
//
// After DLSS this pass runs at output resolution, while the view's SvPosition transforms describe
// the render resolution, so the WorldPosition node gives the wrong ray. ViewportUV is measured in
// the pass's own output viewport, and ScreenToWorld does not depend on resolution. It maps
// (ScreenPos * Depth, Depth, 1) to a world point, so (ScreenPos, 1, 0) gives the ray per unit of
// view depth. The view matrices carry the upscaler's sub-pixel jitter; JitterScale (1) removes it.
constexpr const TCHAR* WorldUiRayCode = TEXT(R"(
float2 ScreenPos = ViewportUV * float2(2, -2) + float2(-1, 1);
ScreenPos += ResolvedView.TemporalAAJitter.xy * JitterScale;
float3 Ray = mul(float4(ScreenPos, 1, 0), ResolvedView.ScreenToWorld).xyz;
float RayLength = max(length(Ray), 0.0001);
float3 Dir = Ray / RayLength;
float MaxT = SceneDepth * RayLength + DepthBias;
float HitT[SLOTS];
float4 HitColor[SLOTS];
int Count = 0;
)");

// One slot: intersects the ray with the panel, whose axes run from its centre to its right and top
// edge, and records the hit when it is on the panel, in front of the eye and not behind the scene
// by more than DepthBias (cm). The tint parameter's A output (PanelNAlpha) is the slot's opacity;
// 0 skips the slot.
constexpr const TCHAR* WorldUiSlotCode = TEXT(R"(
{
    float4 Tint = float4(PanelNTint, PanelNAlpha);
    float3 AX = PanelNAxisX.xyz;
    float3 AY = PanelNAxisY.xyz;
    float3 Normal = cross(AX, AY);
    float Facing = dot(Dir, Normal);
    if (Tint.a > 0 && abs(Facing) > 0.000001)
    {
        float T = dot(PanelNOrigin.xyz - CameraPos, Normal) / Facing;
        float3 Hit = CameraPos + Dir * T - PanelNOrigin.xyz;
        float U = dot(Hit, AX) / dot(AX, AX);
        float V = dot(Hit, AY) / dot(AY, AY);
        if (T > 0 && T <= MaxT && abs(U) <= 1 && abs(V) <= 1)
        {
            float4 S = PanelNTex.SampleLevel(PanelNTexSampler, float2(0.5 + 0.5 * U, 0.5 - 0.5 * V), 0);
            HitT[Count] = T;
            HitColor[Count] = float4(pow(max(S.rgb, 0), PanelGamma) * PanelBrightness * Tint.rgb, S.a * Tint.a);
            Count++;
        }
    }
}
)");

// Sorts the hits from far to near and blends them over the image in that order. The render
// targets are sampled as linear colour; PanelGamma (1/2.2) encodes them for the image after
// tonemapping.
constexpr const TCHAR* WorldUiBlendCode = TEXT(R"(
for (int I = 1; I < Count; I++)
{
    float KeyT = HitT[I];
    float4 KeyColor = HitColor[I];
    int J = I - 1;
    for (; J >= 0; J--)
    {
        if (HitT[J] >= KeyT) break;
        HitT[J + 1] = HitT[J];
        HitColor[J + 1] = HitColor[J];
    }
    HitT[J + 1] = KeyT;
    HitColor[J + 1] = KeyColor;
}
float3 Result = SceneColor;
for (int K = 0; K < Count; K++)
{
    Result = lerp(Result, HitColor[K].rgb, HitColor[K].a);
}
return Result;
)");

FString WorldUiShaderCode()
{
    FString Code = FString(WorldUiRayCode).Replace(TEXT("SLOTS"), *FString::FromInt(WorldUiSlots));
    for (int32 Slot = 0; Slot < WorldUiSlots; ++Slot)
    {
        Code += FString(WorldUiSlotCode).Replace(TEXT("PanelN"), *FString::Printf(TEXT("Panel%d"), Slot));
    }
    return Code + WorldUiBlendCode;
}

UMaterial* WorldUiNewMaterial(const FString& PackagePath)
{
    UPackage* Package = AssetGenAsset::NewPackage(PackagePath);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(PackagePath));
    auto* Material = NewObject<UMaterial>(Package, *AssetGenAsset::NameOf(PackagePath), RF_Public | RF_Standalone);
    Material->MaterialDomain = MD_PostProcess;
    Material->BlendableLocation = BL_AfterTonemapping;
    return Material;
}

void WorldUiAddInput(UMaterialExpressionCustom* Custom, const FString& Name, UMaterialExpression* Expression, int32 Output = 0)
{
    FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
    Input.InputName = *Name;
    Input.Input.Connect(Output, Expression);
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

// The engine exports the StaticClass of neither UMaterialExpressionSceneTexture,
// UMaterialExpressionScreenPosition nor UMaterialExpressionTextureObjectParameter, so these nodes
// are made from their class found by name.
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

// A scene texture, masked to R (depth) or RGB (colour).
UMaterialExpression* WorldUiSceneTexture(UMaterial* Material, ESceneTextureId Id, bool bColor, int32 X, int32 Y)
{
    auto* Scene = static_cast<UMaterialExpressionSceneTexture*>(WorldUiNewByName(Material, TEXT("MaterialExpressionSceneTexture"), X, Y));
    if (Scene == nullptr) return nullptr;
    Scene->SceneTextureId = Id;
    return WorldUiMask(Material, Scene, true, bColor, bColor, X + 200, Y);
}

// The inputs every slot shares: the camera, the pixel, the scene and the layer-wide parameters.
bool WorldUiAddSharedInputs(UMaterial* Material, UMaterialExpressionCustom* Custom)
{
    UMaterialExpression* ScreenPosition = WorldUiNewByName(Material, TEXT("MaterialExpressionScreenPosition"), -1700, -900);
    UMaterialExpression* Depth = WorldUiSceneTexture(Material, PPI_SceneDepth, false, -1700, -800);
    UMaterialExpression* Scene = WorldUiSceneTexture(Material, PPI_PostProcessInput0, true, -1700, -700);
    if (ScreenPosition == nullptr || Depth == nullptr || Scene == nullptr) return false;

    WorldUiAddInput(Custom, TEXT("CameraPos"), Add<UMaterialExpressionCameraPositionWS>(Material, -1300, -1000));
    WorldUiAddInput(Custom, TEXT("ViewportUV"), ScreenPosition);
    WorldUiAddInput(Custom, TEXT("SceneDepth"), Depth);
    WorldUiAddInput(Custom, TEXT("SceneColor"), Scene);
    WorldUiAddInput(Custom, TEXT("DepthBias"), Scalar(Material, TEXT("DepthBias"), 1.0f, -1300, -900));
    WorldUiAddInput(Custom, TEXT("JitterScale"), Scalar(Material, TEXT("JitterScale"), 1.0f, -1300, -800));
    WorldUiAddInput(Custom, TEXT("PanelGamma"), Scalar(Material, TEXT("PanelGamma"), 1.0f / 2.2f, -1300, -700));
    WorldUiAddInput(Custom, TEXT("PanelBrightness"), Scalar(Material, TEXT("PanelBrightness"), 1.0f, -1300, -600));
    return true;
}

// One slot's parameters: PanelNTexture, PanelNOrigin, PanelNAxisX, PanelNAxisY and PanelNTint. The
// tint defaults to opacity 0, so an unused slot draws nothing.
bool WorldUiAddSlotInputs(UMaterial* Material, UMaterialExpressionCustom* Custom, UTexture2D* DefaultTexture, int32 Slot)
{
    const FString Prefix = FString::Printf(TEXT("Panel%d"), Slot);
    const int32 Y = Slot * 700;
    auto* Texture = static_cast<UMaterialExpressionTextureObjectParameter*>(WorldUiNewByName(Material, TEXT("MaterialExpressionTextureObjectParameter"), -1300, Y));
    if (Texture == nullptr) return false;
    Texture->ParameterName = *(Prefix + TEXT("Texture"));
    Texture->Texture = DefaultTexture;
    Texture->SamplerType = SAMPLERTYPE_Color;

    const FLinearColor Zero(0.f, 0.f, 0.f, 0.f);
    WorldUiAddInput(Custom, Prefix + TEXT("Tex"), Texture);
    WorldUiAddInput(Custom, Prefix + TEXT("Origin"), Color(Material, *(Prefix + TEXT("Origin")), Zero, -1300, Y + 150));
    WorldUiAddInput(Custom, Prefix + TEXT("AxisX"), Color(Material, *(Prefix + TEXT("AxisX")), Zero, -1300, Y + 300));
    WorldUiAddInput(Custom, Prefix + TEXT("AxisY"), Color(Material, *(Prefix + TEXT("AxisY")), Zero, -1300, Y + 450));
    // A vector parameter's main output is RGB only, so the opacity comes from its A output.
    auto* Tint = Color(Material, *(Prefix + TEXT("Tint")), FLinearColor(1.f, 1.f, 1.f, 0.f), -1300, Y + 600);
    WorldUiAddInput(Custom, Prefix + TEXT("Tint"), Tint);
    WorldUiAddInput(Custom, Prefix + TEXT("Alpha"), Tint, OutA);
    return true;
}

UMaterialExpressionCustom* WorldUiLayerNode(UMaterial* Material, UTexture2D* DefaultTexture)
{
    auto* Custom = Add<UMaterialExpressionCustom>(Material, -700, 0);
    Custom->Description = TEXT("WorldUiLayer");
    Custom->OutputType = CMOT_Float3;
    Custom->Code = WorldUiShaderCode();
    Custom->Inputs.Reset();
    if (!WorldUiAddSharedInputs(Material, Custom)) return nullptr;
    for (int32 Slot = 0; Slot < WorldUiSlots; ++Slot)
    {
        if (!WorldUiAddSlotInputs(Material, Custom, DefaultTexture, Slot)) return nullptr;
    }
    return Custom;
}

UMaterial* WorldUiLayerMaterial(const FAssetGenContext& Context)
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
    UMaterialExpressionCustom* Layer = WorldUiLayerNode(Material, DefaultTexture);
    if (Layer == nullptr) return nullptr;
    Material->EmissiveColor.Connect(0, Layer);
    return Save(Material, { AssetGen::ModChunk }) ? Material : nullptr;
}
} // namespace

bool WorldUiGen::Generate(const FAssetGenContext& Context)
{
    return WorldUiLayerMaterial(Context) != nullptr;
}
