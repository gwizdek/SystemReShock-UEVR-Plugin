#pragma once

#include <atomic>

#include "vr_throwable_launch.hpp"

// The look of the path: a linear colour and a brightness that scales it. The ribbon's material
// (M_ProjectileTrace) draws Particles.Color, which NS_ProjectileTrace takes from User.TraceColor;
// the plugin sets that to colour × brightness.
struct ProjectileTraceStyle {
    float color[3]{ 0.147f, 1.f, 0.22f };
    float brightness{ 4.f };
};

// The predicted path of a grenade for the aimed throw (vr_aimed_throw.hpp), drawn by the VR
// body's Niagara trail (_BP_VRBody StartProjectileTrace, ProjectileTrace, StopProjectileTrace).
//
// The path shows while VRAimedThrow has a hot grenade: the physical grenade throw is off, a
// grenade is equipped and the trigger armed it. The game sets ArmTimestamp back to -1 when the
// grenade is thrown or when a second trigger press disarms it, so the path then stops.
//
// Every tick the path starts where the aimed throw would spawn the grenade and gets the
// velocity it would give it. Its colour and brightness come from [mines_grenades] in the mod's
// ini; the plugin window changes them. See documentation/grenade-path-visualizer.md.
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

    // The style the plugin window edits. Valid once style_loaded() is true: the game thread
    // reads it from the ini on its first tick.
    static ProjectileTraceStyle& style();
    static bool style_loaded();

    // Writes the style to the ini on the next game tick. Called from the plugin window, which
    // does not run on the game thread.
    static void request_save();

private:
    static void sync_settings();
    static void apply_style(const ThrowContext& context);
    static void start(const ThrowContext& context);

    static bool s_active;
    static ProjectileTraceStyle s_style;
    static ProjectileTraceStyle s_applied;
    static std::atomic<bool> s_loaded;
    static std::atomic<bool> s_save_requested;
};
