#include "vr_quick_consumable_effect.hpp"

#include <optional>
#include <string>

#include "SDK/Engine_classes.hpp"
#include "SDK/Niagara_classes.hpp"
#include "BridgeSDK/_BP_VRBody_classes.hpp"

#include "uevr/API.hpp"
#include "plugin_utils.hpp"

using namespace SDK;
using namespace uevr;

namespace {

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

// The bone on the other hand when it belongs to the hand that did not use the item:
// "RightHandIndex2" becomes "LeftHandIndex2" for the left hand. Other bones stay.
std::optional<std::wstring> bone_on_hand(const std::string& bone, VRHand hand) {
    const std::string from = hand == VRHand::Left ? "RightHand" : "LeftHand";
    const std::string to = hand == VRHand::Left ? "LeftHand" : "RightHand";
    if (bone.rfind(from, 0) != 0) {
        return std::nullopt;
    }
    const std::string moved = to + bone.substr(from.size());
    return std::wstring(moved.begin(), moved.end());
}

} // namespace

void VRQuickConsumableEffect::play(const GameContext& context, VRHand hand, const wchar_t* system_path) {
    if (system_path == nullptr || context.vr_body == nullptr) {
        return;
    }
    auto* system = static_cast<UNiagaraSystem*>(PluginUtils::load_object(system_path));
    USkeletalMeshComponent* mesh = context.vr_body->VRBodyMesh();
    if (!exists(system) || !exists(mesh)) {
        API::get()->log_error("[vr_quick_consumable_effect][play] No effect %ls or no VR body mesh", system_path);
        return;
    }
    // Spawned inactive, so the bones change before the first particles sample them.
    UNiagaraComponent* effect = UNiagaraFunctionLibrary::SpawnSystemAttached(system, mesh, FName{}, FVector{}, FRotator{},
        EAttachLocation::KeepRelativeOffset, true, false, ENCPoolMethod::None, false);
    if (!exists(effect)) {
        API::get()->log_error("[vr_quick_consumable_effect][play] Cannot spawn %ls", system_path);
        return;
    }
    move_bones_to_hand(effect, hand);
    effect->Activate(true);
}

// The effect's skeletal mesh data interfaces are its own copies of the system's user parameters,
// so the change does not reach the system or other effects.
void VRQuickConsumableEffect::move_bones_to_hand(UNiagaraComponent* effect, VRHand hand) {
    TArray<UNiagaraDataInterface*>& interfaces = effect->OverrideParameters.DataInterfaces;
    for (int32 i = 0; i < interfaces.Num(); i++) {
        UNiagaraDataInterface* data_interface = interfaces[i];
        if (!exists(data_interface) || !PluginUtils::is_a<UNiagaraDataInterfaceSkeletalMesh>(data_interface)) {
            continue;
        }
        TArray<FName>& bones = static_cast<UNiagaraDataInterfaceSkeletalMesh*>(data_interface)->FilteredBones;
        for (int32 b = 0; b < bones.Num(); b++) {
            if (const std::optional<std::wstring> moved = bone_on_hand(bones[b].ToString(), hand)) {
                bones[b] = UKismetStringLibrary::Conv_StringToName(moved->c_str());
            }
        }
    }
}
