#include "vr_throwable_body_clearance.hpp"

#include <algorithm>

#include "SDK/Engine_classes.hpp"
#include "SDK/StreamingSaveGameSystem_classes.hpp"

#include "uevr/API.hpp"

using namespace SDK;
using namespace uevr;

std::vector<ThrowBodyClearance::Pending> ThrowBodyClearance::s_pending{};

namespace {

// The VR body mesh's object type, which is also the grenade capsule's own.
constexpr ECollisionChannel kBodyChannel = ECollisionChannel::ECC_GameTraceChannel2;

bool is_alive(UPrimitiveComponent* component) {
    return component != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(component));
}

} // namespace

void ThrowBodyClearance::begin(UWorld* world, UPrimitiveComponent* physics_component) {
    if (physics_component == nullptr) {
        return;
    }
    set_body_response(physics_component, false);
    const float now = UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(world);
    s_pending.push_back({ physics_component, now + kClearanceSeconds });
}

void ThrowBodyClearance::handle_tick(UWorld* world) {
    if (s_pending.empty()) {
        return;
    }
    const float now = UStreamingSaveGameFunctionLibrary::GetPlayTimeInSeconds(world);
    for (Pending& pending : s_pending) {
        if (now < pending.restore_at) {
            continue;
        }
        // A projectile that exploded in the meantime is gone; nothing to restore.
        if (is_alive(pending.component)) {
            set_body_response(pending.component, true);
        }
        pending.component = nullptr;
    }
    s_pending.erase(std::remove_if(s_pending.begin(), s_pending.end(),
        [](const Pending& pending) { return pending.component == nullptr; }), s_pending.end());
}

void ThrowBodyClearance::reset() {
    s_pending.clear();
}

void ThrowBodyClearance::set_body_response(UPrimitiveComponent* component, bool block) {
    component->SetCollisionResponseToChannel(kBodyChannel, block ? ECollisionResponse::ECR_Block : ECollisionResponse::ECR_Ignore);
}
