#include "openxr_locate_hook.hpp"

#include <atomic>

#include <windows.h>

#include "uevr/API.hpp"
#include "openxr_runtime_module.hpp"

using namespace openxr;
using namespace uevr;

namespace {

// The runtime's function, called by the detour. Set by register_inline_hook before it enables
// the hook.
PFN_xrLocateSpace g_original{ nullptr };
bool g_attempted{ false };
LocateHookResult g_result{};

// The detour runs on the thread UEVR updates its poses on; the plugin reads on the game thread.
// An SRW lock needs no C++ runtime, see .claude/rules/build.md about the game's MSVCP140.
SRWLOCK g_lock = SRWLOCK_INIT;
std::array<LocatedSpace, OpenXRLocateHook::kMaxSpaces> g_spaces{};
std::atomic<uint64_t> g_calls{ 0 };

} // namespace

LocateHookResult OpenXRLocateHook::install(XrInstance instance) {
    if (!g_attempted) {
        g_attempted = true;
        g_result = hook(instance);
    }
    return g_result;
}

std::size_t OpenXRLocateHook::snapshot(std::array<LocatedSpace, kMaxSpaces>& out) {
    AcquireSRWLockShared(&g_lock);
    std::size_t count = 0;
    for (const LocatedSpace& space : g_spaces) {
        if (space.space != nullptr) {
            out[count++] = space;
        }
    }
    ReleaseSRWLockShared(&g_lock);
    return count;
}

XrResult OpenXRLocateHook::detour(XrSpace space, XrSpace base_space, XrTime time, XrSpaceLocation* location) {
    const XrResult result = g_original(space, base_space, time, location);
    if (result >= 0 && location != nullptr) {
        record(space, base_space, *location);
    }
    return result;
}

// Updates the space's entry, or replaces the one updated longest ago.
void OpenXRLocateHook::record(XrSpace space, XrSpace base_space, const XrSpaceLocation& location) {
    const uint64_t sequence = ++g_calls;
    AcquireSRWLockExclusive(&g_lock);
    LocatedSpace* entry = &g_spaces.front();
    for (LocatedSpace& candidate : g_spaces) {
        if (candidate.space == space) {
            entry = &candidate;
            break;
        }
        if (candidate.sequence < entry->sequence) {
            entry = &candidate;
        }
    }
    if (entry->space != space) {
        *entry = {};
        entry->space = space;
        entry->position = location.pose.position;
    }
    entry->base_space = base_space;
    entry->flags = location.locationFlags;
    entry->previous_position = entry->position;
    entry->position = location.pose.position;
    entry->sequence = sequence;
    ReleaseSRWLockExclusive(&g_lock);
}

LocateHookResult OpenXRLocateHook::hook(XrInstance instance) {
    if (instance == nullptr) {
        return { false, "UEVR has no XrInstance" };
    }
    std::string message{};
    const HMODULE runtime = OpenXRRuntimeModule::find(&message);
    const PFN_xrGetInstanceProcAddr get_proc_addr = runtime != nullptr ? OpenXRRuntimeModule::negotiate(runtime, &message) : nullptr;
    if (get_proc_addr == nullptr) {
        return { false, message };
    }
    const std::string runtime_name = OpenXRRuntimeModule::file_name(runtime);
    PFN_xrVoidFunction locate_space = nullptr;
    const XrResult result = get_proc_addr(instance, "xrLocateSpace", &locate_space);
    if (result < 0 || locate_space == nullptr) {
        return { false, runtime_name + " returned no xrLocateSpace (" + std::to_string(result) + ")" };
    }
    const int id = API::get()->param()->functions->register_inline_hook(
        reinterpret_cast<void*>(locate_space), reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original));
    if (id < 0) {
        return { false, "UEVR could not hook xrLocateSpace of " + runtime_name };
    }
    return { true, "hooked xrLocateSpace of " + runtime_name };
}
