#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The world UI layer: a post-process material that draws up to 12 widget components' render
// targets over the finished image, after the temporal upscaler (DLSS), so they are not blurred or
// smeared by it. It runs at BL_AfterTonemapping, once per eye view, in one pass for all panels.
// For each pixel it intersects the eye ray with every visible panel's plane, drops the hits where
// the scene is closer, and blends the rest from far to near. The plugin (WorldUiLayer) sets each
// panel's plane every frame from its widget component's transform.
namespace WorldUiGen
{
bool Generate(const FAssetGenContext& Context);
}
