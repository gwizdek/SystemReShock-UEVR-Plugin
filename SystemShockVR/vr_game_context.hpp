#pragma once

namespace SDK {
class UWorld;
class APAWN_Hacker_Simple_C;
class A_BP_VRBody_C;
class U_BP_HandInteractionComponent_C;
}

enum class VRHand;

// The game objects a VR module needs on each call. The plugin fills it (UEVRPlugin::game_context)
// and passes it down, so a module needs no access to the plugin itself. Any pointer can be null:
// the pawn is not a hacker pawn in cyberspace, and the VR body is missing before it spawns.
struct GameContext {
    SDK::UWorld* world{ nullptr };
    SDK::APAWN_Hacker_Simple_C* pawn{ nullptr };
    SDK::A_BP_VRBody_C* vr_body{ nullptr };
};

// The VR body's hand interaction of this hand, or nullptr when the VR body is not valid.
SDK::U_BP_HandInteractionComponent_C* get_hand_interaction(const GameContext& context, VRHand hand);
