#pragma once

#include "vr_aimed_throw.hpp"

// The predicted path of a grenade or a proximity mine for the aimed throw (vr_aimed_throw.hpp),
// drawn by the VR body's Niagara trail (_BP_VRBody ExplosiveProjectileTrace).
//
// The path shows while VRAimedThrow has a hot item: the item's physical throw is off, it is
// equipped and the trigger armed it. The game sets ArmTimestamp back to -1 when the item is
// thrown or when a second trigger press disarms it, so the path then stops.
//
// Every tick the plugin predicts the flight from where the aimed throw would spawn the item,
// with the velocity it would give it and the gravity of its profile (the mine's hover pulls it
// down less than gravity), and gives the points to the trail's User.PointArray.
// _BP_VRBody StartProjectileTrace and StopProjectileTrace show and hide the trail.
//
// The look comes from _BP_VRBody and NS_ProjectileTrace; the plugin also sets
// User.ViewPosition to the head every tick. NS_ProjectileTrace makes each point's width
// max(BaseWidth, distance to ViewPosition × WidthPerDistance) and lowers its alpha by
// BaseWidth / width, so a widened part is as bright as before. Far away a thin ribbon is
// narrower than a pixel and breaks up, worse under DLSS, which renders at a lower resolution.
// See documentation/grenade-path-visualizer.md.
class VRProjectileTrace final
{
public:
    // Called once per engine tick during play, after VRAimedThrow::handle_tick.
    static void handle_tick(const ThrowContext& context);

    // Hides the path if it shows, for example when play stops for a menu.
    static void stop(const ThrowContext& context);

    // Forgets the state without calling the VR body, for example after a level change, when the
    // VR body that drew the path is gone.
    static void reset();

private:
    static void start(const ThrowContext& context);
    static void apply_view_position(const ThrowContext& context);
    static void draw_path(const ThrowContext& context, const VRAimedThrow::Launch& launch);

    static bool s_active;
};
