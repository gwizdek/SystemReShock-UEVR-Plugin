#pragma once

#include "SDK/Engine_classes.hpp"

namespace SDK {
class USceneComponent;
}

// A controller's orientation, as its three world axes.
struct ControllerAxes {
    SDK::FVector forward{};
    SDK::FVector right{};
    SDK::FVector up{};
};

// The spin of the hand and how it turns the throw vector at the release.
//
// The throw vector is an average of the last samples' velocities, so during a swing it points
// where the hand was going a moment ago: on an arc, behind the release direction. The arm turns
// the velocity at about the controller's own angular velocity, so turning the vector by that
// spin times the age of the average brings it forward to the release. For an arm turning stiffly
// about the shoulder this is exact; a wrist flick turns the controller faster than the path, so
// the turn has a strength and a limit.
class VRHandSpin final
{
public:
    static ControllerAxes axes_of(SDK::USceneComponent* component);

    // The rotation from one orientation to the next divided by the seconds between them, in
    // radians per second about a world axis. Half the sum of e x e' over the three axes is the
    // rotation vector of a small turn.
    static SDK::FVector angular_velocity(const ControllerAxes& from, const ControllerAxes& to, float seconds);

    // The mean age, in seconds, of the samples in a VInterpTo average with this tick time and
    // speed: (1 - a) / a ticks with a = delta * speed, plus half a tick because each velocity is
    // measured between two samples.
    static float smoothing_lag(float delta, float interp_speed);

    // The vector turned by spin * lag * strength, at most max_degrees. Its length stays.
    // degrees receives the turn.
    static SDK::FVector led(const SDK::FVector& vector, const SDK::FVector& spin, float lag,
                            float strength, float max_degrees, float* degrees);

private:
    static SDK::FVector rotated(const SDK::FVector& vector, const SDK::FVector& axis, float radians);
};
