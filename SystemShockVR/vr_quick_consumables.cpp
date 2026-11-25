#include "vr_quick_consumables.hpp"

#include <chrono>

#include "SDK/PAWN_Hacker_Simple_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"
#include "BridgeSDK/_BP_HandInteractionComponent_classes.hpp"
#include "BridgeSDK/_BP_InteractionSourceComponent_classes.hpp"
#include "BridgeSDK/_BP_QuickConsumableSourceComponent_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"

using namespace SDK;
using namespace uevr;

namespace {

using Clock = std::chrono::steady_clock;

// The time between the two weak pulses of a refused press.
constexpr float kRefusePulseGap = 0.15f;

const QuickConsumableKind kKinds[] = {
    { .name = "medipatch", .type = E_ENUM_InteractionSourceType::QuickMedipatch, .attribute = VRAttribute::Health },
    { .name = "battery", .type = E_ENUM_InteractionSourceType::QuickBattery, .attribute = VRAttribute::Energy },
};

// What one hand does with its trigger while it is snapped to a quick consumable.
struct HoldState {
    const QuickConsumableKind* kind{ nullptr };
    Clock::time_point start{};
    bool counting{ false };
    // This press used an item or was refused. The next use needs a new trigger press.
    bool done{ false };
    // The second pulse of a refused press is still to come.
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

// A refused press: one weak pulse now, the second one kRefusePulseGap later.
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

bool VRQuickConsumables::handle_trigger(const GameContext& context, VRHand hand, bool trigger_down) {
    HoldState& state = hold(hand);
    U_BP_QuickConsumableSourceComponent_C* source = snapped_source(context, hand);
    const QuickConsumableKind* kind = source != nullptr ? kind_of(source) : nullptr;
    if (kind == nullptr) {
        state = {};
        return false;
    }
    play_second_refuse_pulse(state, hand);
    if (!trigger_down || state.kind != kind) {
        state = { .kind = kind, .start = state.start, .second_pulse_due = state.second_pulse_due };
    }
    if (!trigger_down || state.done) {
        return true;
    }
    if (!state.counting) {
        if (!can_use(context, source, *kind)) {
            state.done = true;
            start_refuse_pulses(state, hand);
            return true;
        }
        state.counting = true;
        state.start = Clock::now();
        haptic_pulse(hand, 0.05f, 0.3f);
        return true;
    }
    if (seconds_since(state.start) >= kHoldSeconds) {
        state.counting = false;
        state.done = true;
        use(context, hand, source, *kind);
    }
    return true;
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

// The source's TryUse calls the item's own UseConsumable: the effect, the sound and one item out
// of the bag. The bag change then updates the slot, which lets the hand go after the last item.
void VRQuickConsumables::use(const GameContext& context, VRHand hand, U_BP_QuickConsumableSourceComponent_C* source, const QuickConsumableKind& kind) {
    bool used = false;
    source->TryUse(context.pawn, &used);
    if (!used) {
        API::get()->log_warn("[vr_quick_consumables][use] %s hand: the %s was not used", VRControllers::hand_name(hand), kind.name);
        return;
    }
    haptic_pulse(hand, 0.15f, 1.0f);
    API::get()->log_warn("[vr_quick_consumables][use] %s hand used a %s", VRControllers::hand_name(hand), kind.name);
}
