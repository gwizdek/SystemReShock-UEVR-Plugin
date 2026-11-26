#include "vr_quick_consumables.hpp"

#include <chrono>

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_InteractionSourceComponent_classes.hpp"
#include "BridgeSDK/_BP_QuickConsumableSourceComponent_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"
#include "vr_quick_consumable_effect.hpp"

using namespace SDK;
using namespace uevr;

namespace {

using Clock = std::chrono::steady_clock;

// The time between the two weak pulses of a refused press.
constexpr float kRefusePulseGap = 0.15f;

const QuickConsumableKind kKinds[] = {
    { .name = "medipatch", .type = E_ENUM_InteractionSourceType::QuickMedipatch, .attribute = VRAttribute::Health,
      .use_effect = nullptr },
    { .name = "battery", .type = E_ENUM_InteractionSourceType::QuickBattery, .attribute = VRAttribute::Energy,
      .use_effect = L"/Game/Art/FirstPerson/Animations/BatteryPack/NS_BatteryHackerFX.NS_BatteryHackerFX" },
};

// What one hand does with its grip while it is snapped to a quick consumable.
struct HoldState {
    const QuickConsumableKind* kind{ nullptr };
    Clock::time_point start{};
    bool counting{ false };
    // This hold used an item or was refused. The next use needs the grip released and held again.
    bool done{ false };
    // The second pulse of a refused hold is still to come.
    bool second_pulse_due{ false };
};

HoldState g_holds[2]{};

HoldState& hold(VRHand hand) {
    return g_holds[hand == VRHand::Left ? 0 : 1];
}

float seconds_since(Clock::time_point start) {
    return std::chrono::duration<float>(Clock::now() - start).count();
}

void haptic_pulse(VRHand hand, float duration, float amplitude) {
    const UEVR_VRData* vr = API::get()->param()->vr;
    UEVR_InputSourceHandle source = hand == VRHand::Left ? vr->get_left_joystick_source() : vr->get_right_joystick_source();
    vr->trigger_haptic_vibration(0.0f, duration, 1.0f, amplitude, source);
}

// A refused hold: one weak pulse now, the second one kRefusePulseGap later.
void start_refuse_pulses(HoldState& state, VRHand hand) {
    haptic_pulse(hand, 0.04f, 0.25f);
    state.start = Clock::now();
    state.second_pulse_due = true;
}

void play_second_refuse_pulse(HoldState& state, VRHand hand) {
    if (state.second_pulse_due && seconds_since(state.start) >= kRefusePulseGap) {
        haptic_pulse(hand, 0.04f, 0.25f);
        state.second_pulse_due = false;
    }
}

} // namespace

bool VRQuickConsumables::handle_grip(const GameContext& context, VRHand hand, bool grip_down) {
    HoldState& state = hold(hand);
    U_BP_QuickConsumableSourceComponent_C* source = snapped_source(context, hand);
    const QuickConsumableKind* kind = source != nullptr ? kind_of(source) : nullptr;
    if (kind == nullptr) {
        // The hand may already have let go on the frame its grip is released.
        const bool released_quick_grip = state.kind != nullptr && !grip_down;
        state = {};
        return released_quick_grip;
    }
    play_second_refuse_pulse(state, hand);
    if (!grip_down || state.kind != kind) {
        state = { .kind = kind, .start = state.start, .second_pulse_due = state.second_pulse_due };
    }
    if (!grip_down || state.done) {
        return true;
    }
    if (!state.counting) {
        state.counting = true;
        state.start = Clock::now();
        return true;
    }
    if (seconds_since(state.start) >= kHoldSeconds) {
        state.counting = false;
        state.done = true;
        finish_hold(context, hand, source, *kind);
    }
    return true;
}

bool VRQuickConsumables::is_snapped(const GameContext& context, VRHand hand) {
    return snapped_source(context, hand) != nullptr;
}

// After the hold: the use with one quick pulse, or two weak pulses when it is refused.
void VRQuickConsumables::finish_hold(const GameContext& context, VRHand hand, U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind) {
    if (!can_use(context, source, kind)) {
        start_refuse_pulses(hold(hand), hand);
        return;
    }
    use(context, hand, source, kind);
}

void VRQuickConsumables::set_in_play(const GameContext& context, bool in_play) {
    g_holds[0] = {};
    g_holds[1] = {};
    if (UKismetSystemLibrary::IsValid(context.vr_body)) {
        context.vr_body->SetQuickConsumablesEnabled(in_play);
    }
}

U_BP_QuickConsumableSourceComponent_C* VRQuickConsumables::snapped_source(const GameContext& context, VRHand hand) {
    U_BP_HandInteractionComponent_C* interaction = get_hand_interaction(context, hand);
    if (interaction == nullptr || !interaction->IsSnappedToInteractionSource()) {
        return nullptr;
    }
    U_BP_InteractionSourceComponent_C* source = interaction->ActiveInteractionSource();
    if (!UKismetSystemLibrary::IsValid(source) || !PluginUtils::is_a<U_BP_QuickConsumableSourceComponent_C>(source)) {
        return nullptr;
    }
    return static_cast<U_BP_QuickConsumableSourceComponent_C*>(source);
}

const QuickConsumableKind* VRQuickConsumables::kind_of(U_BP_InteractionSourceComponent_C* source) {
    const E_ENUM_InteractionSourceType type = source->Type();
    for (const QuickConsumableKind& kind : kKinds) {
        if (kind.type == type) {
            return &kind;
        }
    }
    return nullptr;
}

// Refused when the attribute is full, or when the source has nothing to use or the game has
// disabled the equipment (CanUse). The ratio ignores the medipatch's healing over time, so a
// second patch can be used while the first one heals, as in the game.
bool VRQuickConsumables::can_use(const GameContext& context, U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind) {
    if (context.pawn == nullptr) {
        return false;
    }
    const float ratio = VRAttributes::ratio(context.pawn, kind.attribute);
    if (ratio >= kFullFraction) {
        API::get()->log_warn("[vr_quick_consumables][can_use] No %s: %s is full (%.0f %%)", kind.name,
            kind.attribute == VRAttribute::Health ? "health" : "energy", ratio * 100.f);
        return false;
    }
    bool result = false;
    source->CanUse(context.pawn, &result);
    if (!result) {
        API::get()->log_warn("[vr_quick_consumables][can_use] No %s: none left or equipment disabled", kind.name);
    }
    return result;
}

// The source's TryUse calls the item's own UseConsumable (the effect and one item out of the bag)
// and plays the use sounds. The plugin adds the montage's visual effect, which a Blueprint cannot
// move to the left hand. The bag change then updates the slot, which lets the hand go after the
// last item.
void VRQuickConsumables::use(const GameContext& context, VRHand hand, U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind) {
    bool used = false;
    source->TryUse(context.pawn, &used);
    if (!used) {
        API::get()->log_warn("[vr_quick_consumables][use] %s hand: the %s was not used", VRControllers::hand_name(hand), kind.name);
        return;
    }
    haptic_pulse(hand, 0.08f, 0.7f);
    VRQuickConsumableEffect::play(context, hand, kind.use_effect);
    API::get()->log_warn("[vr_quick_consumables][use] %s hand used a %s", VRControllers::hand_name(hand), kind.name);
}
