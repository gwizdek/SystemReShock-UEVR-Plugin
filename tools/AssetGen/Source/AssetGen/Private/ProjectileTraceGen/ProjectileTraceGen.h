#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The material of the grenade path's ribbon in NS_ProjectileTrace (see
// documentation\explosives.md, "The predicted path"). It copies the look of the game's laser beam
// (M_HoloSimple): additive and unlit, a bright core with soft edges across the ribbon, the
// laser's 3D noise (VT_VolumetricNoise, see VolumetricNoiseStandIn.h) flowing along the ribbon,
// and a fade-in where the ribbon starts at the hand. The colour
// is the particle colour times its alpha. NS_ProjectileTrace takes it from User.TraceColor,
// a default set in the editor.
namespace ProjectileTraceGen
{
bool Generate(const FAssetGenContext& Context);
}
