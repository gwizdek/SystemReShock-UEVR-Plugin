#include "vr_headlamp_aim.hpp"

#include <algorithm>
#include <cmath>

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_InteractionSourceComponent_classes.hpp"
#include "BridgeSDK/_ENUM_InteractionSourceType_structs.hpp"

#include "uevr/API.hpp"
#include "vr_controllers.hpp"
#include "vr_headlamp.hpp"
#include "vr_headlamp_mounts.hpp"

using namespace SDK;
using namespace uevr;

namespace {

// True while the light hangs on PlayerCamera, while the left hand reaches for a weapon's grip.
bool g_on_weapon = false;
// True while the light's direction blends toward the weapon (blend_light).
bool g_blending = false;
// The blend's weight, or a negative value while it does not blend.
float g_blend_weight = -1.f;
// Ticks in a row the blend kept its last weight because the hand had no weapon grip source.
int g_grace_ticks = 0;

// Releasing the grip button on a weapon grip runs the hand's TryRelease, which clears its
// ActiveInteractionSource; the hand's next tick (HandleInteractionSources) channels the grip
// again. The plugin's tick in between would turn the light to the hand for one tick, so the
// blend keeps its last weight for up to this many ticks before it ends.
constexpr int kGraceTicks = 3;

// The hand's active source is a weapon's offhand grip. The source's type tells a weapon grip; the
// pose does not, since the minipistol and the magnum use the hand's general Grab pose for it.
bool has_weapon_grip_source(U_BP_HandInteractionComponent_C* hand) {
    U_BP_InteractionSourceComponent_C* source = hand->ActiveInteractionSource();
    if (!UKismetSystemLibrary::IsValid(source)) {
        return false;
    }
    const E_ENUM_InteractionSourceType type = source->Type();
    return type == E_ENUM_InteractionSourceType::GunOffhandGrip || type == E_ENUM_InteractionSourceType::MeleeOffhandGrip;
}

// The left hand's pose weight while it channels a weapon's offhand grip, or a negative value.
// The hand's Blueprint (HandleInteractionSources) channels the nearest source as soon as the
// hand is near it, with or without the grip button, and raises the weight from 0 at the
// source's outer distance to 1 at its inner distance; snapped, the weight is 1.
float weapon_grip_weight(const GameContext& context) {
    U_BP_HandInteractionComponent_C* hand = get_hand_interaction(context, VRHand::Left);
    if (!UKismetSystemLibrary::IsValid(hand) || !hand->IsChannelingInteractionSource() || !has_weapon_grip_source(hand)) {
        return -1.f;
    }
    return std::clamp(hand->InteractionPoseWeight(), 0.f, 1.f);
}

// The pose weight eased out: (1 - e^(-k w)) / (1 - e^(-k)), with k the tuning's blend curve.
float ease_out(float weight, float k) {
    if (k < 0.01f) {
        return weight;
    }
    return (1.f - std::exp(-k * weight)) / (1.f - std::exp(-k));
}

// Turns the light between the left hand's forward (weight 0) and PlayerCamera's (weight 1),
// wherever it hangs.
bool blend_light(const GameContext& context, USpotLightComponent* light, float weight) {
    if (context.pawn == nullptr || !UKismetSystemLibrary::IsValid(context.pawn->PlayerCamera)
        || !UKismetSystemLibrary::IsValid(context.vr_body)) {
        return false;
    }
    static const FName hand_bone = UKismetStringLibrary::Conv_StringToName(HeadlampMounts::kHandBone);
    const FRotator hand = context.vr_body->VRBodyMesh()->GetSocketRotation(hand_bone);
    const FRotator weapon = context.pawn->PlayerCamera->K2_GetComponentRotation();
    HeadlampMounts::set_world_direction(light, UKismetMathLibrary::RLerp(hand, weapon, weight, true));
    return true;
}

void stop_blending(USpotLightComponent* light) {
    HeadlampMounts::reset_direction(light);
    g_blending = false;
    g_blend_weight = -1.f;
    g_grace_ticks = 0;
}

// The blend's weight this tick: the eased pose weight, the last weight for a few ticks while the
// hand briefly has no weapon grip source (kGraceTicks), or a negative value.
float blend_weight(const GameContext& context, const HeadlampTuning& tuning) {
    const float pose_weight = weapon_grip_weight(context);
    if (pose_weight >= 0.f) {
        g_grace_ticks = 0;
        return ease_out(pose_weight, tuning.blend_curve);
    }
    if (g_blending && ++g_grace_ticks <= kGraceTicks) {
        return g_blend_weight;
    }
    return -1.f;
}

void mount_on_weapon(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    if (!HeadlampMounts::on_weapon(context, light, tuning)) {
        return;
    }
    g_on_weapon = true;
    API::get()->log_warn("[vr_headlamp_aim][mount_on_weapon] light on the weapon");
}

void leave_weapon(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    HeadlampMounts::on_hand(context, light, tuning);
    g_on_weapon = false;
    API::get()->log_warn("[vr_headlamp_aim][leave_weapon] light back on the hand");
}

} // namespace

// As soon as the left hand reaches for a weapon's grip (pose weight above 0) the light hangs on
// PlayerCamera, and its direction blends from the hand's forward to the barrel's by the eased
// weight; fully on the grip it points along the barrel. Below that it is on the hand again.
void VRHeadlampAim::update(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    const float weight = blend_weight(context, tuning);
    if (weight <= 0.f) {
        leave(context, light, tuning);
        return;
    }
    if (!g_on_weapon) {
        mount_on_weapon(context, light, tuning);
    }
    if (!blend_light(context, light, weight)) {
        leave(context, light, tuning);
        return;
    }
    g_blending = true;
    g_blend_weight = weight;
}

void VRHeadlampAim::leave(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    if (g_on_weapon) {
        leave_weapon(context, light, tuning);
    }
    if (g_blending) {
        stop_blending(light);
    }
}

void VRHeadlampAim::reset() {
    g_on_weapon = false;
    g_blending = false;
    g_blend_weight = -1.f;
    g_grace_ticks = 0;
}

float VRHeadlampAim::weapon_blend() {
    return g_blend_weight;
}

bool VRHeadlampAim::is_on_weapon() {
    return g_on_weapon;
}
