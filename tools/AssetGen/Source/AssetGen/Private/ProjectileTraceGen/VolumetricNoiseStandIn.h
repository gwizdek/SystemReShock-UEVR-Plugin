#pragma once

#include "CoreMinimal.h"

class UVolumeTexture;

// A stand-in for the game's 3D noise texture VT_VolumetricNoise, at the game's path in chunk 0,
// never shipped. The laser beam's material (M_HoloSimple) pans through that texture; materials
// that sample the stand-in compile against it, and in the game the reference resolves to the
// real texture. Its settings match the cooked game's: 8-bit grayscale, sRGB, Grayscale
// compression, so the material uses the same sampler type. The voxels are tileable value noise,
// for the editor preview only.
namespace VolumetricNoiseStandIn
{
UVolumeTexture* Make(bool bOverwrite);
}
