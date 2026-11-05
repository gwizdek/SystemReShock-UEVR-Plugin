#pragma once

#include "SDK/PAWN_Hacker_Implant_classes.hpp"

// The health and energy rings on the wrist device. A plane with MAT_WristVitals lies over the
// screen of the pawn's MediaReaderMesh, which the VR body carries on the left wrist. The game
// gives that mesh its model only once the player has the data reader, so the plane is made then.
//
// The game's own screen content, the TriOp logo or the incoming-message animation, moves into the
// inner ring; the reader's screen under the plane stays black.
//
// The Vital Bars Style setting on the VR options page picks the flipbooks: Worm (chevrons) or
// Radial (octagon pieces).
//
// The values are the pawn's health and energy attributes, read from its COMP_AttribManager the way
// the game's HUD reads them. Frame k of a ring has 24 - k lit segments; see
// tools/AssetGen/Resources/WristVitals/README.md.
class VRWristVitals final
{
public:
    // Makes the plane when the reader has its model, and shows the pawn's current values. Call
    // every engine tick while the Hacker Implant pawn is played.
    static void update(SDK::APAWN_Hacker_Implant_C* pawn);
    // Forgets the plane. Call at a level change, before it is destroyed.
    static void reset();
};
