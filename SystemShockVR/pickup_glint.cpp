#include "pickup_glint.hpp"

#include "SDK/Engine_classes.hpp"

#include "uevr/API.hpp"

using namespace SDK;
using namespace uevr;

void PickupGlint::stop(UMeshComponent* mesh, const char* name) {
    try {
        if (!UKismetSystemLibrary::IsValid(mesh)) {
            API::get()->log_warn("[pickup_glint][stop] no %s mesh", name);
            return;
        }
        // Makes a dynamic instance of each material that has the parameter.
        mesh->SetScalarParameterValueOnMaterials(UKismetStringLibrary::Conv_StringToName(L"GlintSpeed"), 0.f);
        API::get()->log_warn("[pickup_glint][stop] %s", name);
    }
    catch (...) {
        API::get()->log_error("[pickup_glint][stop] Exception");
    }
}
