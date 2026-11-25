#pragma once

namespace SDK {
class APAWN_SystemShockCharacter_C;
}

// An attribute of the player's pawn that the plugin reads.
enum class VRAttribute {
    Health,
    Energy,
};

// The pawn's health and energy, read from its COMP_AttribManager the way the game's HUD reads
// them. The attributes are AttributeDef assets of the game's own C++ module
// (/Game/Blueprints/Attributes/), so no mod Blueprint can read them; the wrist vitals and the
// quick consumables read them here.
class VRAttributes final
{
public:
    // The attribute's value over its maximum, 0 to 1. -1 when the pawn has no such attribute yet.
    static float ratio(SDK::APAWN_SystemShockCharacter_C* pawn, VRAttribute attribute);
};
