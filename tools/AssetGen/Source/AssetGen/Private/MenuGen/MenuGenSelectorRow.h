#pragma once

#include "CoreMinimal.h"

class FMenuGenBlueprint;
class UUserWidget;

// The row _OPTION_VR_MultiSelector, a child of the game's WIDGET_Settings_MultiSelector: a
// setting with named choices that the player steps through with the arrows, like the game's
// Hotbar Style. Like the toggle and slider rows it is its own store: SettingName, and SavedValue
// and DefaultValue as the index of a choice. Choices holds the choices' texts.
namespace MenuGenSelectorRow
{
struct FSpec
{
    const TCHAR* Label;
    const TCHAR* Description;
    const TCHAR* Setting;
    TArray<const TCHAR*> Choices;
    int32 Default;
};

bool Members(FMenuGenBlueprint& BP);
bool Logic(FMenuGenBlueprint& BP);
// Sets one row instance in the list from its spec.
void Fill(UUserWidget* Row, const FSpec& Spec);
}
