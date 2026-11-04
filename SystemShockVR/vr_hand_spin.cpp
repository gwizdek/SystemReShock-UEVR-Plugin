#include "vr_hand_spin.hpp"

#include <algorithm>
#include <cmath>

using namespace SDK;

namespace {

constexpr float kDegToRad = 0.0174532925f;
constexpr float kRadToDeg = 57.2957795f;
// Below this spin, in radians per second, the vector is not turned.
constexpr float kMinSpin = 0.001f;

FVector cross(const FVector& a, const FVector& b) {
    return FVector{ a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X };
}

} // namespace

ControllerAxes VRHandSpin::axes_of(USceneComponent* component) {
    return { component->GetForwardVector(), component->GetRightVector(), component->GetUpVector() };
}

FVector VRHandSpin::angular_velocity(const ControllerAxes& from, const ControllerAxes& to, float seconds) {
    if (seconds <= 0.f) {
        return {};
    }
    const FVector sum = cross(from.forward, to.forward) + cross(from.right, to.right) + cross(from.up, to.up);
    return sum * (0.5f / seconds);
}

float VRHandSpin::smoothing_lag(float delta, float interp_speed) {
    const float share = std::clamp(delta * interp_speed, 0.f, 1.f);
    const float ticks = share > 0.f ? (1.f - share) / share : 0.f;
    return (ticks + 0.5f) * delta;
}

FVector VRHandSpin::led(const FVector& vector, const FVector& spin, float lag, float strength,
                        float max_degrees, float* degrees) {
    *degrees = 0.f;
    const float rate = static_cast<float>(spin.Magnitude());
    if (rate < kMinSpin || strength <= 0.f) {
        return vector;
    }
    const float radians = std::min(rate * lag * strength, max_degrees * kDegToRad);
    *degrees = radians * kRadToDeg;
    return rotated(vector, spin * (1.f / rate), radians);
}

// Rodrigues' rotation. It uses the same cross product as angular_velocity, so a turn measured
// there is reproduced here in UE's coordinates.
FVector VRHandSpin::rotated(const FVector& vector, const FVector& axis, float radians) {
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    const float along = static_cast<float>(axis.Dot(vector));
    return vector * cosine + cross(axis, vector) * sine + axis * (along * (1.f - cosine));
}
