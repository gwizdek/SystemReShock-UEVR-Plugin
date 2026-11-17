#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The material of the grenade path's ribbon in NS_ProjectileTrace (see
// documentation\grenade-path-visualizer.md). It copies the look of the game's laser beam
// (M_HoloSimple): additive and unlit, a bright core with soft edges across the ribbon, a slow
// shimmer from world-space noise, and a fade-in where the ribbon starts at the hand. The colour
// is the particle colour times its alpha. NS_ProjectileTrace takes it from User.TraceColor,
// which the plugin sets to the colour and brightness from the mod's ini.
namespace ProjectileTraceGen
{
bool Generate(const FAssetGenContext& Context);
}
