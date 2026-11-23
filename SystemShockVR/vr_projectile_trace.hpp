#pragma once

#include "vr_aimed_throw.hpp"

namespace SDK {
class UNiagaraComponent;
}

// The predicted path of a grenade or a proximity mine for the aimed throw (vr_aimed_throw.hpp),
// one per hand, drawn by that hand's Niagara trail on the VR body (_BP_VRBody
// ExplosiveProjectileTraceLeft and ExplosiveProjectileTraceRight, children of the motion
// controllers).
//
// A hand's path shows while VRAimedThrow has a hot item in that hand: the item's physical throw
// is off and the trigger armed it. It stops when the item is thrown or disarmed.
//
// Every tick the plugin calls _BP_VRBody ProjectileTrace(Hand, ...) with where the aimed throw
// would spawn the item, the velocity it would give it and the gravity of its profile (the mine's
// hover pulls it down less than gravity; 0 is the world's gravity), all in world space. The
// Blueprint predicts the flight and gives the points to the trail in the trail component's own
// space, because NS_ProjectileTrace simulates in local space: the ribbon then moves with the
// hand between two updates. StartProjectileTrace(Hand) and StopProjectileTrace(Hand) show and
// hide it.
//
// The look comes from _BP_VRBody and NS_ProjectileTrace; the plugin also sets
// User.ViewPosition to the head every tick, in the trail's space like the points.
// NS_ProjectileTrace makes each point's width max(BaseWidth, distance to ViewPosition ×
// WidthPerDistance) and lowers its alpha by BaseWidth / width, so a widened part is as bright as
// before. Far away a thin ribbon is narrower than a pixel and breaks up, worse under DLSS, which
// renders at a lower resolution.
// See documentation/explosives.md, "The aimed throw" and "The predicted path".
class VRProjectileTrace final
{
public:
    // Called once per engine tick during play, after VRAimedThrow::handle_tick.
    static void handle_tick(const ThrowContext& context);

    // Hides every path that shows, for example when play stops for a menu.
    static void stop(const ThrowContext& context);

    // Forgets the state without calling the VR body, for example after a level change, when the
    // VR body that drew the paths is gone.
    static void reset();

private:
    static void update_hand(const ThrowContext& context, VRHand hand);
    static void start(const ThrowContext& context, VRHand hand);
    static void stop_hand(const ThrowContext& context, VRHand hand);
    static void apply_view_position(const ThrowContext& context, SDK::UNiagaraComponent* trail);
    static SDK::UNiagaraComponent* trail(const ThrowContext& context, VRHand hand);
    static bool& active(VRHand hand);

    static bool s_active_left;
    static bool s_active_right;
};
