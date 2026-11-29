#pragma once

namespace SDK {
class UMeshComponent;
}

// The game's pickup materials add a glint that sweeps over the item (the material function
// MFUNC_PickupGlint, its speed from the GlintSpeed parameter, its phase from custom primitive
// data 4). The VR body shows some pickup meshes in the hands, for example the headlamp and the
// access card, where the glint looks like a fault. With GlintSpeed 0 it stays out of sight.
class PickupGlint final
{
public:
    // Gives each of the mesh's materials a dynamic instance with GlintSpeed 0. name is for the log.
    static void stop(SDK::UMeshComponent* mesh, const char* name);
};
