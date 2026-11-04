#pragma once

#include <string>

#include <windows.h>

#include "openxr_minimal.hpp"

// The OpenXR runtime DLL that UEVR's built-in loader loaded, and its xrGetInstanceProcAddr.
class OpenXRRuntimeModule final
{
public:
    // The loaded module that exports xrNegotiateLoaderRuntimeInterface. With several, the one
    // the active runtime manifest names: XR_RUNTIME_JSON, else the ActiveRuntime registry value.
    // nullptr with the reason in message when there is none or it cannot be told apart.
    static HMODULE find(std::string* message);

    // Negotiates with the runtime as the OpenXR loader does. nullptr with the reason in message
    // when the runtime refuses.
    static openxr::PFN_xrGetInstanceProcAddr negotiate(HMODULE runtime, std::string* message);

    static std::string file_name(HMODULE module);

private:
    static std::string active_runtime_file_name();
    static std::string manifest_path();
    static std::string library_path_in(const std::string& manifest);
};
