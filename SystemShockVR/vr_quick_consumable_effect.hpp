#pragma once

#include "vr_controllers.hpp"
#include "vr_game_context.hpp"

namespace SDK {
class UNiagaraComponent;
}

// The Niagara effect that the game's use montage spawns when it consumes an item, played for a
// quick use. The battery's NS_BatteryHackerFX draws arcs between finger bones of the arms mesh.
// The game's arms use a battery in the right hand, so the effect's bones are RightHand*. A quick
// slot is used with the left hand, so play() moves the bones of its copy to the hand that used
// the item; the VR body's rig has the same bone names. The game's left-hand version,
// NS_PowerStationHackerFX, also plays a welding sound and has no flare, so it is not used.
class VRQuickConsumableEffect final
{
public:
    // Spawns the Niagara system at system_path on the VR body's mesh, as the montage's notify
    // attaches it to the arms mesh, with its finger bones on hand. Does nothing for a null path.
    static void play(const GameContext& context, VRHand hand, const wchar_t* system_path);

private:
    static void move_bones_to_hand(SDK::UNiagaraComponent* effect, VRHand hand);
};
