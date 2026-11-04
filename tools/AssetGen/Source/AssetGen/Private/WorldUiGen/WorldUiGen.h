#pragma once

#include "CoreMinimal.h"

struct FAssetGenContext;

// The world UI panel: a post-process material that draws one widget component's render target
// over the finished image, after the temporal upscaler (DLSS), so the panel is not blurred or
// smeared by it. It runs at BL_AfterTonemapping, once per eye view. For each pixel it intersects
// the eye ray with the panel's plane and hides the panel where the scene is closer than the
// plane. The plugin sets the plane every frame from the widget component's transform.
namespace WorldUiGen
{
bool Generate(const FAssetGenContext& Context);
}
