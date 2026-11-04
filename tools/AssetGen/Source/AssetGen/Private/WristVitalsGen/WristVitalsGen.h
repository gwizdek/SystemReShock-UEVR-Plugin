#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The health and energy rings on the wrist device's screen: the two ring flipbooks and the
// material that shows one frame of each (chunk 10). The plugin puts the material on a plane
// over the reader's screen and sets the frames from the player's health and energy.
namespace WristVitalsGen
{
bool Generate(const FAssetGenContext& Context);
}
