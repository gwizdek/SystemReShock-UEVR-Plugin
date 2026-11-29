#include "vr_controllers.hpp"

#include <algorithm>
#include <cmath>

#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "uevr/API.hpp"

using namespace SDK;

A_BP_VRBody_C* VRControllers::s_vr_body{ nullptr };
AActor* VRControllers::s_pawn{ nullptr };
bool VRControllers::s_has_pawn_location{ false };
FVector VRControllers::s_pawn_location{};
ControllerState VRControllers::s_left{};
ControllerState VRControllers::s_right{};
VRControllers::VelocityHistory VRControllers::s_left_history{};
VRControllers::VelocityHistory VRControllers::s_right_history{};
VelocitySmoothing VRControllers::s_smoothing{};
SpeedHold VRControllers::s_speed_hold{};

namespace {

FVector cross(const FVector& a, const FVector& b) {
    return FVector{ a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X };
}

ControllerAxes axes_of(USceneComponent* component) {
    return { component->GetForwardVector(), component->GetRightVector(), component->GetUpVector() };
}

// The rotation from one orientation to the next divided by the seconds between them. Half the
// sum of e x e' over the three axes is the rotation vector of a small turn.
FVector angular_velocity(const ControllerAxes& from, const ControllerAxes& to, float seconds) {
    const FVector sum = cross(from.forward, to.forward) + cross(from.right, to.right) + cross(from.up, to.up);
    return sum * (0.5f / seconds);
}

} // namespace

// A new VR body means new controller components, and a new pawn a new reference; a move from
// the old ones would be a jump.
void VRControllers::update(A_BP_VRBody_C* vr_body, AActor* pawn, float delta) {
    update_tracking();
    if (vr_body != s_vr_body || pawn != s_pawn) {
        reset();
        s_vr_body = vr_body;
        s_pawn = pawn;
    }
    if (vr_body == nullptr || delta <= 0.f) {
        return;
    }
    const FVector pawn_velocity = pawn_move_velocity(pawn, delta);
    read_motion(vr_body, VRHand::Left, delta, pawn_velocity);
    read_motion(vr_body, VRHand::Right, delta, pawn_velocity);
}

// Keeps the tracking state, which belongs to the runtime, not to the VR body.
void VRControllers::reset() {
    s_left = { .tracking = s_left.tracking };
    s_right = { .tracking = s_right.tracking };
    s_left_history = {};
    s_right_history = {};
    s_has_pawn_location = false;
}

const ControllerState& VRControllers::get(VRHand hand) {
    return state(hand);
}

UMotionControllerComponent* VRControllers::component(A_BP_VRBody_C* vr_body, VRHand hand) {
    if (vr_body == nullptr) {
        return nullptr;
    }
    return hand == VRHand::Left ? vr_body->MotionControllerLeft() : vr_body->MotionControllerRight();
}

VelocitySmoothing& VRControllers::smoothing() {
    return s_smoothing;
}

SpeedHold& VRControllers::speed_hold() {
    return s_speed_hold;
}

const char* VRControllers::hand_name(VRHand hand) {
    return hand == VRHand::Left ? "left" : "right";
}

void VRControllers::haptic_pulse(VRHand hand, float duration, float amplitude) {
    const UEVR_VRData* vr = uevr::API::get()->param()->vr;
    UEVR_InputSourceHandle source = hand == VRHand::Left ? vr->get_left_joystick_source() : vr->get_right_joystick_source();
    vr->trigger_haptic_vibration(0.0f, duration, 1.0f, amplitude, source);
}

// The pawn's move since the tick before, in world units per second. Zero without a pawn and on
// the first tick with it.
FVector VRControllers::pawn_move_velocity(AActor* pawn, float delta) {
    if (pawn == nullptr) {
        return {};
    }
    const FVector location = pawn->K2_GetActorLocation();
    const FVector velocity = s_has_pawn_location ? (location - s_pawn_location) * (1.f / delta) : FVector{};
    s_pawn_location = location;
    s_has_pawn_location = true;
    return velocity;
}

// The first read after a reset only gives a location; the velocities stay zero until the next.
void VRControllers::read_motion(A_BP_VRBody_C* vr_body, VRHand hand, float delta, const FVector& pawn_velocity) {
    USceneComponent* controller = component(vr_body, hand);
    if (controller == nullptr) {
        return;
    }
    ControllerState& current = state(hand);
    const FVector location = controller->K2_GetComponentLocation();
    const ControllerAxes axes = axes_of(controller);
    if (current.valid) {
        current.raw_velocity = (location - current.location) * (1.f / delta);
        current.raw_relative_velocity = current.raw_velocity - pawn_velocity;
        current.angular_velocity = angular_velocity(current.axes, axes, delta);
        const bool tracked = current.tracking == ControllerTrackingState::Tracked;
        record(history(hand), { current.raw_velocity, current.raw_relative_velocity, tracked });
    }
    apply_smoothing(current, history(hand));
    update_held_velocity(current, history(hand), delta);
    current.location = location;
    current.axes = axes;
    current.valid = true;
}

void VRControllers::record(VelocityHistory& history, const VelocitySample& sample) {
    history.samples[history.next] = sample;
    history.next = (history.next + 1) % kMaxSmoothingTicks;
    history.count = std::min(history.count + 1, kMaxSmoothingTicks);
}

void VRControllers::apply_smoothing(ControllerState& current, const VelocityHistory& history) {
    if (!s_smoothing.enabled) {
        current.velocity = current.raw_velocity;
        current.relative_velocity = current.raw_relative_velocity;
        return;
    }
    current.velocity = smoothed(history, &VelocitySample::world, current.raw_velocity);
    current.relative_velocity = smoothed(history, &VelocitySample::relative, current.raw_relative_velocity);
}

// The smoothed velocity, with the newest tick's speed when speed_from_last_tick is on.
FVector VRControllers::smoothed(const VelocityHistory& history, FVector VelocitySample::* field, const FVector& raw) {
    const FVector average = smoothed_velocity(history, s_smoothing.ticks, field, raw);
    return s_smoothing.speed_from_last_tick ? with_length(average, static_cast<float>(raw.Magnitude()), raw) : average;
}

// The direction of a vector at another length. Without a usable direction, as when the samples
// cancel out at a turn, the fallback.
FVector VRControllers::with_length(const FVector& direction, float length, const FVector& fallback) {
    constexpr float kMinDirectionLength = 1.f;
    const float current = static_cast<float>(direction.Magnitude());
    if (current < kMinDirectionLength) {
        return fallback;
    }
    return direction * (length / current);
}

// A rise of the newest tick's relative speed is a new peak. Below the peak, the held speed lies
// between the newest speed and the peak, by hold_weight. Only tracked ticks set a peak: an
// estimated pose can jump.
void VRControllers::update_held_velocity(ControllerState& current, VelocityHistory& history, float delta) {
    const float speed = static_cast<float>(current.raw_relative_velocity.Magnitude());
    history.since_peak += delta;
    float held = speed + std::max(history.peak_speed - speed, 0.f) * hold_weight(history.since_peak);
    if (current.tracking == ControllerTrackingState::Tracked && speed >= held) {
        history.peak_speed = speed;
        history.since_peak = 0.f;
        held = speed;
    }
    current.held_relative_velocity = s_speed_hold.enabled
        ? with_length(current.relative_velocity, held, current.relative_velocity)
        : current.relative_velocity;
}

// How much of the drop since the peak is held back: 1 / (1 + (t / hold)^steepness / 9). Near 1
// well before hold_seconds, 0.9 at hold_seconds, then falling fast towards 0.
float VRControllers::hold_weight(float since_peak) {
    if (s_speed_hold.hold_seconds <= 0.f) {
        return 0.f;
    }
    const float ratio = since_peak / s_speed_hold.hold_seconds;
    return 1.f / (1.f + std::pow(ratio, s_speed_hold.steepness) / 9.f);
}

// The average of one velocity of the tracked samples among the last ticks. Samples the runtime
// reported as not tracked, or whose state is unknown, are left out. With none left, the raw
// velocity of this tick.
FVector VRControllers::smoothed_velocity(const VelocityHistory& history, int ticks,
                                         FVector VelocitySample::* field, const FVector& raw) {
    const int window = std::min(std::clamp(ticks, kMinSmoothingTicks, kMaxSmoothingTicks), history.count);
    FVector sum{};
    int used = 0;
    for (int age = 1; age <= window; ++age) {
        const VelocitySample& sample = history.samples[(history.next - age + kMaxSmoothingTicks) % kMaxSmoothingTicks];
        if (sample.tracked) {
            sum = sum + sample.*field;
            ++used;
        }
    }
    return used > 0 ? sum * (1.f / static_cast<float>(used)) : raw;
}

ControllerState& VRControllers::state(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}

VRControllers::VelocityHistory& VRControllers::history(VRHand hand) {
    return hand == VRHand::Left ? s_left_history : s_right_history;
}
