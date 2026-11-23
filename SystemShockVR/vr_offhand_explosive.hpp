#pragma once

#include "vr_throwable_launch.hpp"

namespace SDK {
class U_BP_ExplosivesHandlerComponent_C;
}

// The grenade or mine a hand holds through its explosives handler (_BP_ExplosivesHandlerComponent
// on the VR body) instead of through the game's equipped handheld: the offhand's explosive from
// the body slot. The handler Blueprint keeps it (HeldExplosive, bHeldExplosiveArmed), shows it in
// the hand and plays the fuse beep; the plugin arms it and throws it.
//
// The game never equips it, and the same manager can be the main hand's equipped one. So nothing
// here calls the game functions that act on the equipped handheld (HandlePrimaryAttack,
// TryArmExplosive, ThrowExplosive) or touches the manager's fuse timers and ArmTimestamp.
//
// See documentation/explosives.md, "The explosives handler".
class VROffhandExplosive final
{
public:
    // The handheld explosive the hand's handler holds, or nullptr.
    static SDK::UITEM_HandheldExplosive_Base_C* held(const ThrowContext& context, VRHand hand);

    static bool is_armed(const ThrowContext& context, VRHand hand);

    // The handler stores the state and starts or stops the fuse beep and the arm animation.
    static void set_armed(const ThrowContext& context, VRHand hand, bool armed);

    // Takes one item of release.item's type out of the bag, throws it from the hand with the
    // shared launch steps and empties the hand. A grenade's fuse starts at the throw. When no
    // item is left, nothing is thrown and the hand still lets go. Returns the projectile, or
    // nullptr when none was thrown.
    static SDK::AExplosiveProjectile_Base_C* throw_item(const ThrowContext& context, const ThrowRelease& release);

    // Empties the hand: the handler disarms, hides the hand mesh and lets the slot show the
    // explosive again. Nothing changes in the inventory.
    static void let_go(const ThrowContext& context, VRHand hand);

    // Called on every game state change. In play (Citadel Station) the VR body's slot may show
    // an explosive. Otherwise (MFD, menus, cyberspace, pseudospace, death) the slot is off and
    // both hands let go of their explosives, as the game holsters the main hand's weapon then.
    static void set_in_play(const ThrowContext& context, bool in_play);

private:
    static SDK::U_BP_ExplosivesHandlerComponent_C* handler(const ThrowContext& context, VRHand hand);
};
