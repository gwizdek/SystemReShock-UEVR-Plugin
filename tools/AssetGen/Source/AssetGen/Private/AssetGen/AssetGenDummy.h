#pragma once

#include "CoreMinimal.h"
#include "MenuGen/MenuGenTypes.h"

class FMenuGenBlueprint;
class UBlueprint;

// A dummy Blueprint of one of the game's classes, at the game's path. It holds only the members
// the mod uses, with the game's names, parameters and pure flags, and is saved in chunk 0, which
// is never shipped. In the game the real class is loaded instead.
//
// An existing dummy is kept, also with -Overwrite, because other dummies and the mod's
// Blueprints refer to it. Only the members it lacks are added, so a second run changes nothing.
struct FAssetGenDummy
{
    TSharedPtr<FMenuGenBlueprint> BP;
    // Whether Finish must compile and save it.
    bool bChanged = false;

    UClass* Class() const;
    UBlueprint* Blueprint() const;

    // Loads the dummy at Path, or creates it with Parent. A null Parent only loads: for a
    // hand-made dummy that a generator completes but never creates.
    static TOptional<FAssetGenDummy> LoadOrCreate(const TCHAR* Path, UClass* Parent);

    void EnsureVariable(const TCHAR* Name, const FEdGraphPinType& Type);
    void EnsureDispatcher(const TCHAR* Name, const TArray<FMenuGenParam>& Params);
    void EnsureFunction(const TCHAR* Name, const TArray<FMenuGenParam>& Inputs, const TArray<FMenuGenParam>& Outputs, bool bPure);

    // Compiles and saves it in chunk 0 when something changed.
    bool Finish();
};

namespace AssetGenDummy
{
FMenuGenParam Param(const TCHAR* Name, const FEdGraphPinType& Type);

// The Blueprint class of a package path ("/Game/A/B" -> "/Game/A/B.B_C"), or null (logged).
UClass* LoadClass(const TCHAR* PackagePath);

// A class pin limited to MetaClass and its children.
FEdGraphPinType ClassOf(UClass* MetaClass);

// A class with no members of its own, so the mod's Blueprints can name it. Null when Parent is
// null or the dummy cannot be made.
UClass* MakeEmpty(const TCHAR* Path, UClass* Parent);
} // namespace AssetGenDummy
