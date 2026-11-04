#include "vr_hand_motion.hpp"

#include <algorithm>
#include <cmath>

#include "SDK/HeadMountedDisplay_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"
#include "controller_tracking.hpp"

using namespace SDK;
using namespace uevr;

A_BP_VRBody_C* VRHandMotion::s_vr_body{ nullptr };
VRHandMotion::Throw VRHandMotion::s_left{};
VRHandMotion::Throw VRHandMotion::s_right{};
HandMotionSettings VRHandMotion::s_settings{};

namespace {

constexpr float kDegToRad = 0.0174532925f;
// FMath's KINDA_SMALL_NUMBER, which VInterpTo compares the squared distance with.
constexpr float kKindaSmallNumber = 1.e-4f;

// FMath::VInterpTo, which KismetMathLibrary::VInterpTo calls: moves delta * speed of the way to
// the target, all of it when that is 1 or more or the speed is 0.
FVector interp_to(const FVector& current, const FVector& target, float delta, float speed) {
    if (speed <= 0.f) {
        return target;
    }
    const FVector distance = target - current;
    if (distance.Dot(distance) < kKindaSmallNumber) {
        return target;
    }
    return current + distance * std::clamp(delta * speed, 0.f, 1.f);
}

const char* hand_name(VRHand hand) {
    return hand == VRHand::Left ? "left" : "right";
}

} // namespace

// A new VR body means new controller components; samples of the old ones would show as a jump.
void VRHandMotion::sample(A_BP_VRBody_C* vr_body, float delta) {
    if (vr_body != s_vr_body) {
        reset();
        s_vr_body = vr_body;
    }
    if (vr_body == nullptr || delta <= 0.f) {
        return;
    }
    sample_hand(vr_body, VRHand::Left, delta);
    sample_hand(vr_body, VRHand::Right, delta);
}

void VRHandMotion::start(VRHand hand) {
    hand_throw(hand) = {};
    hand_throw(hand).building = true;
}

void VRHandMotion::stop(VRHand hand) {
    hand_throw(hand).building = false;
}

void VRHandMotion::reset() {
    s_left = {};
    s_right = {};
}

UMotionControllerComponent* VRHandMotion::controller(A_BP_VRBody_C* vr_body, VRHand hand) {
    if (vr_body == nullptr) {
        return nullptr;
    }
    return hand == VRHand::Left ? vr_body->MotionControllerLeft() : vr_body->MotionControllerRight();
}

// The current build when it is usable, else the one kept from before the last loss.
HandThrowMotion VRHandMotion::throw_motion(VRHand hand) {
    const Throw& current = hand_throw(hand);
    const HandRelease kind = release_kind(current.current, s_settings.min_samples);
    if (kind == HandRelease::LostTracking && current.has_before_loss) {
        const Build& kept = current.before_loss;
        return motion_of(kept, kept_release_kind(kept), true);
    }
    return motion_of(current.current, kind, false);
}

// A kept vector is a throw only when it caught the swing. A slow one measured the hand waiting
// before it, and the swing itself went untracked: that gets the lost tracking toss, never a drop.
HandRelease VRHandMotion::kept_release_kind(const Build& kept) {
    const float speed = static_cast<float>(kept.vector.Magnitude());
    if (kept.valid_samples < s_settings.min_samples_before_loss || speed < s_settings.min_throw_speed) {
        return HandRelease::LostTracking;
    }
    if (!kept.runtime_tracking && kept.travel < s_settings.min_travel) {
        return HandRelease::LostTracking;
    }
    return HandRelease::Tracked;
}

// A hand held still drops the item. Otherwise the vector is a throw when it was built from
// enough samples. Without the runtime's tracking state for every sample, the travel and speed
// checks must also pass: lost tracking can look like slow, smooth hand motion.
HandRelease VRHandMotion::release_kind(const Build& build, int needed_samples) {
    if (build.valid_samples < needed_samples) {
        return HandRelease::LostTracking;
    }
    const float speed = static_cast<float>(build.vector.Magnitude());
    if (speed < s_settings.still_speed) {
        return HandRelease::Still;
    }
    if (build.runtime_tracking) {
        return HandRelease::Tracked;
    }
    if (build.travel < s_settings.min_travel || speed < s_settings.min_throw_speed) {
        return HandRelease::LostTracking;
    }
    return HandRelease::Tracked;
}

HandThrowMotion VRHandMotion::motion_of(const Build& build, HandRelease kind, bool before_loss) {
    HandThrowMotion motion{};
    motion.kind = kind;
    const float lag = VRHandSpin::smoothing_lag(build.last_delta, s_settings.interp_speed);
    motion.velocity = VRHandSpin::led(build.vector, build.spin, lag, s_settings.spin_lead,
                                      s_settings.max_lead_degrees, &motion.lead_degrees);
    motion.valid_samples = build.valid_samples;
    motion.travel = build.travel;
    motion.lost = before_loss;
    motion.runtime_tracking = build.runtime_tracking;
    return motion;
}

HandMotionSettings& VRHandMotion::settings() {
    return s_settings;
}

void VRHandMotion::sample_hand(A_BP_VRBody_C* vr_body, VRHand hand, float delta) {
    Throw& current = hand_throw(hand);
    if (!current.building) {
        return;
    }
    UMotionControllerComponent* component = controller(vr_body, hand);
    if (component == nullptr) {
        return;
    }
    Reading reading{};
    reading.location = component->K2_GetComponentLocation();
    reading.axes = VRHandSpin::axes_of(component);
    reading.tracking = s_settings.use_runtime_tracking ? ControllerTracking::state(hand) : ControllerTrackingState::Unknown;
    reading.delta = delta;
    add_sample(current, hand, reading);
}

// A build starts with the first tracked sample, which only gives a location; the velocities
// start with the second. Until then, untracked samples are skipped.
void VRHandMotion::add_sample(Throw& current, VRHand hand, const Reading& reading) {
    Build& build = current.current;
    const bool not_tracked = reading.tracking == ControllerTrackingState::NotTracked;
    if (!build.has_location) {
        if (!not_tracked) {
            start_build(current, hand, reading);
        }
        return;
    }
    if (reading.tracking == ControllerTrackingState::Unknown) {
        build.runtime_tracking = false;
    }
    Candidate candidate{};
    candidate.location = reading.location;
    candidate.velocity = (reading.location - build.location) * (1.f / reading.delta);
    candidate.predicted = build.location + build.velocity * reading.delta;
    candidate.axes = reading.axes;
    candidate.tracking = reading.tracking;
    candidate.delta = reading.delta;
    const SampleCheck result = not_tracked ? SampleCheck::NotTracked : check(build, candidate);
    if (result == SampleCheck::Valid) {
        accept(build, candidate);
    }
    else {
        reject(current, hand, candidate, result);
    }
}

void VRHandMotion::start_build(Throw& current, VRHand hand, const Reading& reading) {
    if (current.restarting) {
        current.restarting = false;
        API::get()->log_warn("[vr_hand_motion][start_build] %s hand: tracked again, new vector", hand_name(hand));
    }
    current.current.location = reading.location;
    current.current.axes = reading.axes;
    current.current.has_location = true;
    ++current.current.valid_samples;
}

// Before the first velocity there is nothing to predict from, so that sample is always valid.
// The slowdown and turn back checks stand in for the runtime's state: with it they only
// rejected the real end of a wind-up, where the hand turns round fast.
VRHandMotion::SampleCheck VRHandMotion::check(const Build& current, const Candidate& candidate) {
    if (!current.has_velocity) {
        return SampleCheck::Valid;
    }
    if ((candidate.location - candidate.predicted).Magnitude() > s_settings.max_jump) {
        return SampleCheck::Jump;
    }
    if (candidate.tracking == ControllerTrackingState::Tracked) {
        return SampleCheck::Valid;
    }
    const float last_speed = static_cast<float>(current.velocity.Magnitude());
    const float speed = static_cast<float>(candidate.velocity.Magnitude());
    if ((last_speed - speed) / candidate.delta > s_settings.max_slowdown) {
        return SampleCheck::Slowdown;
    }
    if (last_speed >= s_settings.turn_check_speed && speed > 0.f) {
        const float cosine = static_cast<float>(current.velocity.Dot(candidate.velocity)) / (last_speed * speed);
        if (cosine < std::cos(s_settings.max_turn_degrees * kDegToRad)) {
            return SampleCheck::TurnBack;
        }
    }
    return SampleCheck::Valid;
}

void VRHandMotion::accept(Build& current, const Candidate& candidate) {
    current.travel += static_cast<float>((candidate.location - current.location).Magnitude());
    current.location = candidate.location;
    current.velocity = candidate.velocity;
    current.has_velocity = true;
    current.vector = interp_to(current.vector, candidate.velocity, candidate.delta, s_settings.interp_speed);
    update_spin(current, candidate);
    current.invalid_in_row = 0;
    ++current.valid_samples;
}

// The turn since the last valid sample, over all the ticks since then: a rejected sample keeps
// no orientation.
void VRHandMotion::update_spin(Build& current, const Candidate& candidate) {
    current.axes_age += candidate.delta;
    current.last_spin = VRHandSpin::angular_velocity(current.axes, candidate.axes, current.axes_age);
    current.spin = interp_to(current.spin, current.last_spin, candidate.delta, s_settings.interp_speed);
    current.axes = candidate.axes;
    current.axes_age = 0.f;
    current.last_delta = candidate.delta;
}

// The prediction stands in for the sample: the hand moves on with the last valid velocity.
void VRHandMotion::reject(Throw& current, VRHand hand, const Candidate& candidate, SampleCheck reason) {
    static const char* const kReasonNames[]{ "valid", "jump", "turn back", "slowdown", "not tracked" };
    Build& build = current.current;
    ++build.invalid_in_row;
    API::get()->log_warn("[vr_hand_motion][reject] %s hand: %s, speed %.0f -> %.0f, %.1f from prediction",
        hand_name(hand), kReasonNames[static_cast<int>(reason)], build.velocity.Magnitude(),
        candidate.velocity.Magnitude(), (candidate.location - candidate.predicted).Magnitude());
    if (build.invalid_in_row >= s_settings.lost_after) {
        lose_tracking(current, hand);
        return;
    }
    build.location = candidate.predicted;
    build.vector = interp_to(build.vector, build.velocity, candidate.delta, s_settings.interp_speed);
    build.spin = interp_to(build.spin, build.last_spin, candidate.delta, s_settings.interp_speed);
    build.axes_age += candidate.delta;
}

// Keeps the build when it is long enough to use, and starts over with the next tracked sample.
void VRHandMotion::lose_tracking(Throw& current, VRHand hand) {
    const Build& build = current.current;
    const bool usable = build.valid_samples >= s_settings.min_samples_before_loss;
    API::get()->log_warn("[vr_hand_motion][lose_tracking] %s hand: tracking lost after %d valid samples, vector %.0f, %s",
        hand_name(hand), build.valid_samples, build.vector.Magnitude(), usable ? "kept" : "too short to keep");
    if (usable) {
        current.before_loss = build;
        current.has_before_loss = true;
    }
    current.current = {};
    current.restarting = true;
}

VRHandMotion::Throw& VRHandMotion::hand_throw(VRHand hand) {
    return hand == VRHand::Left ? s_left : s_right;
}
