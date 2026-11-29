#include "vr_headlamp_mounts.hpp"

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "vr_headlamp.hpp"

using namespace SDK;

namespace {

// The game's own roll of the light. It turns the light function (the cookie), not the beam.
constexpr FRotator kLightRotation{ 0.f, 0.f, 90.f };

void attach(USpotLightComponent* light, USceneComponent* parent, const wchar_t* socket) {
    light->K2_AttachToComponent(
        parent,
        UKismetStringLibrary::Conv_StringToName(socket),
        EAttachmentRule::SnapToTarget,
        EAttachmentRule::SnapToTarget,
        EAttachmentRule::KeepWorld,
        false
    );
}

void place(USpotLightComponent* light, const FVector& location) {
    light->K2_SetRelativeLocationAndRotation(location, kLightRotation, false, nullptr, true);
}

} // namespace

bool HeadlampMounts::on_hand(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body)) {
        return false;
    }
    attach(light, context.vr_body->VRBodyMesh(), kHandBone);
    place(light, { tuning.location[0] + tuning.light_forward, tuning.location[1], tuning.location[2] });
    return true;
}

bool HeadlampMounts::on_weapon(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    if (context.pawn == nullptr || !UKismetSystemLibrary::IsValid(context.pawn->PlayerCamera)) {
        return false;
    }
    attach(light, context.pawn->PlayerCamera, L"None");
    place_on_weapon(light, tuning);
    return true;
}

bool HeadlampMounts::on_head(const GameContext& context, USpotLightComponent* light, const HeadlampTuning& tuning) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body) || !UKismetSystemLibrary::IsValid(context.vr_body->HMDComponent())) {
        return false;
    }
    attach(light, context.vr_body->HMDComponent(), L"None");
    place_on_head(light, tuning);
    return true;
}

void HeadlampMounts::place_on_weapon(USpotLightComponent* light, const HeadlampTuning& tuning) {
    place(light, { tuning.weapon_forward, 0.f, 0.f });
}

void HeadlampMounts::place_on_head(USpotLightComponent* light, const HeadlampTuning& tuning) {
    place(light, { tuning.head_forward, 0.f, 0.f });
}

void HeadlampMounts::set_world_direction(USpotLightComponent* light, const FRotator& rotation) {
    light->K2_SetWorldRotation(UKismetMathLibrary::ComposeRotators(kLightRotation, rotation), false, nullptr, true);
}

void HeadlampMounts::reset_direction(USpotLightComponent* light) {
    light->K2_SetRelativeRotation(kLightRotation, false, nullptr, true);
}
