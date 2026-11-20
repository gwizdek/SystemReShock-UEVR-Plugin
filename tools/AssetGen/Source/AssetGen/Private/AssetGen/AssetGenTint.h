#pragma once

#include "CoreMinimal.h"

class UMaterialParameterCollection;

// A dummy of the game's tint parameter collection, MPC_UserTintParameters, at the game's path
// in chunk 0, never shipped. Materials that read it compile against it; in the game the
// reference resolves to the real collection, so they show the UI colour the player picks.
namespace AssetGenTint
{
// Keeps the dummy on disk when it matches the game's collection, with or without -Overwrite, so
// its file does not change. Creates it again when it is missing, cannot be loaded or differs,
// for example after it was edited in the editor.
UMaterialParameterCollection* MakeCollection();
}
