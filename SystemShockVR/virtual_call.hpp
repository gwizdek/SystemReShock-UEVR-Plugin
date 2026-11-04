#pragma once

#include <string>

#include "SDK/CoreUObject_classes.hpp"

// Calls a Blueprint function the way a Blueprint does: the version of the object's own class,
// or of the nearest parent class that has one.
//
// The SDK's generated wrappers look the function up by the name of the class they were
// generated for (UClass::GetFunction with that class name). Called through a parent class's
// wrapper, a child's override never runs. AExplosiveProjectile_Base_C::GetExplosivePhysicsComponent,
// for example, returns nullptr, while AGrenadeProjectile_Base_C's override returns the capsule.
class VirtualCall final
{
public:
    // The most derived function with this name on the object's class, or nullptr.
    static SDK::UFunction* find(const SDK::UObject* object, const std::string& name);

    // Calls it with the generated parameter struct of any class in the chain; overrides keep
    // their parent's parameters. Returns false when the object has no such function.
    template <class Params>
    static bool call(SDK::UObject* object, const std::string& name, Params& params) {
        SDK::UFunction* function = find(object, name);
        if (function == nullptr) {
            return false;
        }
        object->ProcessEvent(function, &params);
        return true;
    }

    // The same for a function without parameters.
    static bool call(SDK::UObject* object, const std::string& name);
};
