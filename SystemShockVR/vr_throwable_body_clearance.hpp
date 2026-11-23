#pragma once

#include <vector>

namespace SDK {
class UWorld;
class UPrimitiveComponent;
}

// Lets a thrown projectile pass through the player's own VR body for a moment.
//
// VRBodyMesh collides with physics (QueryAndPhysics) as a PickupPhysicsBody, and a grenade's
// capsule blocks PickupPhysicsBody. A grenade released behind the back or close to the body hit
// the body's physics bodies and dropped at the feet. The projectile now ignores that channel
// for kClearanceSeconds and then blocks it again, as the game does for enemy grenades with
// PhysicsBody (EVENT_UpdateEnemyExplosiveCollisionResponse). See documentation/explosives.md.
class ThrowBodyClearance final
{
public:
    // Called right after the spawn, before the launch velocity.
    static void begin(SDK::UWorld* world, SDK::UPrimitiveComponent* physics_component);

    // Called once per engine tick. Restores the response of every projectile whose time is up.
    static void handle_tick(SDK::UWorld* world);

    // Forgets every projectile, for example after a level change.
    static void reset();

private:
    // Long enough to clear the body at the slowest toss, short enough not to pass through
    // pickups lying further away.
    static constexpr float kClearanceSeconds = 0.3f;

    struct Pending {
        SDK::UPrimitiveComponent* component{ nullptr };
        float restore_at{ 0.f };
    };

    static void set_body_response(SDK::UPrimitiveComponent* component, bool block);

    static std::vector<Pending> s_pending;
};
