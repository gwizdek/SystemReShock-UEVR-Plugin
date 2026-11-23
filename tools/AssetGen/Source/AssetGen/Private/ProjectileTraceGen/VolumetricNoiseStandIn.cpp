#include "VolumetricNoiseStandIn.h"

#include "AssetGen/AssetGenAsset.h"
#include "Engine/VolumeTexture.h"

namespace
{
constexpr const TCHAR* NoisePath = TEXT("/Game/Art/Materials/LayeredMaterials/Volumetrics/VT_VolumetricNoise");
constexpr int32 NoiseSize = 64;

// A random value in 0..1 for a lattice point; Period makes the noise tile.
float LatticeValue(int32 X, int32 Y, int32 Z, int32 Period)
{
    uint32 Hash = uint32(X % Period) * 73856093u ^ uint32(Y % Period) * 19349663u ^ uint32(Z % Period) * 83492791u;
    Hash = (Hash ^ (Hash >> 13)) * 0x5bd1e995u;
    Hash ^= Hash >> 15;
    return float(Hash & 0xFFFF) / 65535.f;
}

float Smooth(float T)
{
    return T * T * (3.f - 2.f * T);
}

// Trilinear value noise with Period lattice cells across the texture.
float ValueNoise(int32 X, int32 Y, int32 Z, int32 Period)
{
    const float Cell = float(NoiseSize) / Period;
    const float FX = X / Cell, FY = Y / Cell, FZ = Z / Cell;
    const int32 X0 = int32(FX), Y0 = int32(FY), Z0 = int32(FZ);
    const float TX = Smooth(FX - X0), TY = Smooth(FY - Y0), TZ = Smooth(FZ - Z0);
    auto Edge = [&](int32 DY, int32 DZ)
    {
        return FMath::Lerp(LatticeValue(X0, Y0 + DY, Z0 + DZ, Period), LatticeValue(X0 + 1, Y0 + DY, Z0 + DZ, Period), TX);
    };
    const float Near = FMath::Lerp(Edge(0, 0), Edge(1, 0), TY);
    const float Far = FMath::Lerp(Edge(0, 1), Edge(1, 1), TY);
    return FMath::Lerp(Near, Far, TZ);
}

void WriteVoxel(int32 X, int32 Y, int32 Z, void* Out)
{
    const float Value = 0.65f * ValueNoise(X, Y, Z, 8) + 0.35f * ValueNoise(X, Y, Z, 16);
    *static_cast<uint8*>(Out) = uint8(FMath::Clamp(Value, 0.f, 1.f) * 255.f);
}
} // namespace

UVolumeTexture* VolumetricNoiseStandIn::Make(bool bOverwrite)
{
    const FString Path = NoisePath;
    if (AssetGenAsset::Exists(Path) && !bOverwrite) return AssetGenAsset::LoadExisting<UVolumeTexture>(Path);

    UPackage* Package = AssetGenAsset::NewPackage(Path);
    AssetGenAsset::Evict(Package, AssetGenAsset::NameOf(Path));
    auto* Texture = NewObject<UVolumeTexture>(Package, *AssetGenAsset::NameOf(Path), RF_Public | RF_Standalone);
    if (!Texture->UpdateSourceFromFunction(&WriteVoxel, NoiseSize, NoiseSize, NoiseSize, TSF_G8))
    {
        UE_LOG(LogAssetGen, Error, TEXT("Cannot fill %s"), *Path);
        return nullptr;
    }
    Texture->CompressionSettings = TC_Grayscale;
    Texture->SRGB = true;
    Texture->PostEditChange();
    return AssetGenAsset::Save(Texture, {}) ? Texture : nullptr;
}
