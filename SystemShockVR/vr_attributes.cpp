#include "vr_attributes.hpp"

#include "uevr/API.hpp"

#include "SDK/AttributeSystem_classes.hpp"
#include "SDK/COMP_AttribManager_classes.hpp"
#include "SDK/PAWN_SystemShockCharacter_classes.hpp"

#include "plugin_utils.hpp"

using namespace uevr;
using namespace SDK;

namespace {

// The attribute assets, by VRAttribute.
constexpr const wchar_t* kAttributePaths[] = {
    L"/Game/Blueprints/Attributes/ATTRIB_Health.ATTRIB_Health",
    L"/Game/Blueprints/Attributes/ATTRIB_Energy.ATTRIB_Energy",
};

UAttributeDef* g_attributes[2]{};

bool exists(UObject* object) {
    return object != nullptr && API::UObjectHook::exists(reinterpret_cast<API::UObject*>(object));
}

// The attribute asset, loaded on the first use and again when it was freed.
UAttributeDef* attribute_def(VRAttribute attribute) {
    const int index = static_cast<int>(attribute);
    UAttributeDef*& cached = g_attributes[index];
    if (!exists(cached)) {
        cached = static_cast<UAttributeDef*>(PluginUtils::load_object(kAttributePaths[index]));
    }
    return cached;
}

} // namespace

float VRAttributes::ratio(APAWN_SystemShockCharacter_C* pawn, VRAttribute attribute) {
    if (!exists(pawn)) return -1.f;
    UCOMP_AttribManager_C* manager = pawn->COMP_AttribManager;
    UAttributeDef* definition = attribute_def(attribute);
    if (!exists(manager) || !exists(definition)) return -1.f;
    UAttribInstance* instance = manager->GetAttribInstance(definition);
    if (!exists(instance)) return -1.f;
    const float max = instance->GetMaxValue();
    return max > 0.f ? instance->GetValue() / max : 0.f;
}
