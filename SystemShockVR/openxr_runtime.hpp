#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "openxr_minimal.hpp"

// One space as the last xrLocateSpace calls for it returned it.
struct LocatedSpace {
    openxr::XrSpace space{ nullptr };
    openxr::XrSpace base_space{ nullptr };
    openxr::XrSpaceLocationFlags flags{ 0 };
    openxr::XrVector3f position{};
    // The position of the call before, so a reader one call late still finds the space.
    openxr::XrVector3f previous_position{};
    // The hook's call count at the last update. Grows while the runtime locates the space.
    uint64_t sequence{ 0 };
};

struct RuntimeHookResult {
    bool installed{ false };
    // What was hooked, or why nothing was.
    std::string message;
};

// The OpenXR runtime that UEVR uses, watched through a hook on the runtime's own xrLocateSpace,
// so the plugin sees the location flags UEVR gets for the controllers. UEVR keeps those flags to
// itself, and it builds the OpenXR loader into UEVRBackend.dll, so there is no loader import to
// hook. The runtime's function is the one every runtime has (WMR, Oculus, SteamVR, Virtual
// Desktop and others), and the one every API layer finally calls.
//
// The runtime DLL is the loaded module that exports xrNegotiateLoaderRuntimeInterface. With
// several, it is the one the active runtime manifest names: XR_RUNTIME_JSON, else the
// ActiveRuntime registry value. The plugin negotiates with it as the loader does, gets its
// xrGetInstanceProcAddr, and asks that for xrLocateSpace with UEVR's XrInstance. The hook goes in
// through UEVR's register_inline_hook; UEVR removes it when it unloads the plugins, and the hot
// loader before it swaps the plugin.
class OpenXRRuntime final
{
public:
    static constexpr std::size_t kMaxSpaces = 16;

    // Installs the hook once. Later calls return the first result.
    static RuntimeHookResult install(openxr::XrInstance instance);

    // Copies the recorded spaces into out and returns how many there are.
    static std::size_t snapshot(std::array<LocatedSpace, kMaxSpaces>& out);

private:
    static RuntimeHookResult hook(openxr::XrInstance instance);
    static openxr::XrResult detour(openxr::XrSpace space, openxr::XrSpace base_space,
                                   openxr::XrTime time, openxr::XrSpaceLocation* location);
    static void record(openxr::XrSpace space, openxr::XrSpace base_space, const openxr::XrSpaceLocation& location);
};
