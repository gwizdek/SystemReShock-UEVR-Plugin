#include "vr_game_context.hpp"

#include "SDK/Engine_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "vr_controllers.hpp"

using namespace SDK;

U_BP_HandInteractionComponent_C* get_hand_interaction(const GameContext& context, VRHand hand) {
    if (!UKismetSystemLibrary::IsValid(context.vr_body)) {
        return nullptr;
    }
    return hand == VRHand::Left ? context.vr_body->HandInteractionLeft() : context.vr_body->HandInteractionRight();
}
