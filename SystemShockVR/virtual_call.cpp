#include "virtual_call.hpp"

using namespace SDK;

UFunction* VirtualCall::find(const UObject* object, const std::string& name) {
    if (object == nullptr) {
        return nullptr;
    }
    for (const UStruct* type = object->Class; type != nullptr; type = type->Super) {
        for (UField* field = type->Children; field != nullptr; field = field->Next) {
            if (field->HasTypeFlag(EClassCastFlags::Function) && field->GetName() == name) {
                return static_cast<UFunction*>(field);
            }
        }
    }
    return nullptr;
}

bool VirtualCall::call(UObject* object, const std::string& name) {
    UFunction* function = find(object, name);
    if (function == nullptr) {
        return false;
    }
    object->ProcessEvent(function, nullptr);
    return true;
}
