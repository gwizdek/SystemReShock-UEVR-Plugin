#include "openxr_runtime.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <fstream>
#include <iterator>
#include <vector>

#include "uevr/API.hpp"

using namespace openxr;
using namespace uevr;

namespace {

constexpr const char* kNegotiateExport = "xrNegotiateLoaderRuntimeInterface";
constexpr std::size_t kMaxModules = 1024;
constexpr DWORD kMaxPath = 1024;

// The runtime's function, called by the detour. Set by register_inline_hook before it enables
// the hook.
PFN_xrLocateSpace g_original{ nullptr };
bool g_attempted{ false };
RuntimeHookResult g_result{};

// The detour runs on the thread UEVR updates its poses on; the plugin reads on the game thread.
// An SRW lock needs no C++ runtime, see .claude/rules/build.md about the game's MSVCP140.
SRWLOCK g_lock = SRWLOCK_INIT;
std::array<LocatedSpace, OpenXRRuntime::kMaxSpaces> g_spaces{};
std::atomic<uint64_t> g_calls{ 0 };

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string after_last_separator(const std::string& path) {
    const std::size_t separator = path.find_last_of("\\/");
    return separator == std::string::npos ? path : path.substr(separator + 1);
}

std::string file_name(HMODULE module) {
    char path[kMaxPath]{};
    GetModuleFileNameA(module, path, kMaxPath);
    return after_last_separator(path);
}

// Every loaded module that exports the runtime negotiation. API layers export a different one.
std::vector<HMODULE> runtime_candidates() {
    std::vector<HMODULE> modules(kMaxModules);
    DWORD needed = 0;
    const DWORD bytes = static_cast<DWORD>(modules.size() * sizeof(HMODULE));
    if (!EnumProcessModules(GetCurrentProcess(), modules.data(), bytes, &needed)) {
        return {};
    }
    modules.resize(std::min<std::size_t>(needed / sizeof(HMODULE), modules.size()));
    std::vector<HMODULE> candidates{};
    for (HMODULE module : modules) {
        if (GetProcAddress(module, kNegotiateExport) != nullptr) {
            candidates.push_back(module);
        }
    }
    return candidates;
}

std::string joined_names(const std::vector<HMODULE>& modules) {
    std::string names{};
    for (HMODULE module : modules) {
        names += (names.empty() ? "" : ", ") + file_name(module);
    }
    return names;
}

// The manifest the OpenXR loader uses: XR_RUNTIME_JSON when set, else the system's active runtime.
std::string manifest_path() {
    char path[kMaxPath]{};
    if (GetEnvironmentVariableA("XR_RUNTIME_JSON", path, kMaxPath) > 0) {
        return path;
    }
    DWORD size = kMaxPath;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\OpenXR\\1", "ActiveRuntime",
                     RRF_RT_REG_SZ, nullptr, path, &size) != ERROR_SUCCESS) {
        return {};
    }
    return path;
}

// The "library_path" string of the manifest's runtime object. A JSON reader would be more than
// this one value needs; the only escape a Windows path holds is the doubled backslash.
std::string library_path_in(const std::string& manifest) {
    std::ifstream file(manifest, std::ios::binary);
    const std::string text{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    const std::size_t key = text.find("\"library_path\"");
    const std::size_t open = key == std::string::npos ? key : text.find('"', text.find(':', key));
    if (open == std::string::npos) {
        return {};
    }
    std::string value{};
    for (std::size_t i = open + 1; i < text.size() && text[i] != '"'; ++i) {
        value += text[i] == '\\' && i + 1 < text.size() ? text[++i] : text[i];
    }
    return value;
}

std::string active_runtime_file_name() {
    const std::string manifest = manifest_path();
    return manifest.empty() ? std::string{} : after_last_separator(library_path_in(manifest));
}

// nullptr with the reason in message when there is no runtime or it cannot be told apart.
HMODULE find_runtime(std::string* message) {
    const std::vector<HMODULE> candidates = runtime_candidates();
    if (candidates.empty()) {
        *message = "no loaded module exports xrNegotiateLoaderRuntimeInterface";
        return nullptr;
    }
    if (candidates.size() == 1) {
        return candidates.front();
    }
    const std::string active = lower(active_runtime_file_name());
    for (HMODULE module : candidates) {
        if (!active.empty() && lower(file_name(module)) == active) {
            return module;
        }
    }
    *message = "several OpenXR runtimes are loaded (" + joined_names(candidates) +
        ") and none is the active runtime '" + active + "'";
    return nullptr;
}

// Negotiates with the runtime as the OpenXR loader does. nullptr with the reason in message
// when the runtime refuses.
PFN_xrGetInstanceProcAddr negotiate(HMODULE runtime, std::string* message) {
    const auto negotiate_fn = reinterpret_cast<PFN_xrNegotiateLoaderRuntimeInterface>(GetProcAddress(runtime, kNegotiateExport));
    XrNegotiateLoaderInfo info{};
    info.structType = kLoaderInterfaceStructLoaderInfo;
    info.structVersion = kLoaderInfoStructVersion;
    info.structSize = sizeof(info);
    info.minInterfaceVersion = 1;
    info.maxInterfaceVersion = kCurrentLoaderRuntimeVersion;
    info.minApiVersion = make_version(1, 0, 0);
    info.maxApiVersion = make_version(1, 0x3ff, 0xfff);
    XrNegotiateRuntimeRequest request{};
    request.structType = kLoaderInterfaceStructRuntimeRequest;
    request.structVersion = kRuntimeInfoStructVersion;
    request.structSize = sizeof(request);
    const XrResult result = negotiate_fn(&info, &request);
    if (result < 0 || request.getInstanceProcAddr == nullptr) {
        *message = "xrNegotiateLoaderRuntimeInterface of " + file_name(runtime) + " failed with " + std::to_string(result);
        return nullptr;
    }
    return request.getInstanceProcAddr;
}

} // namespace

RuntimeHookResult OpenXRRuntime::install(XrInstance instance) {
    if (!g_attempted) {
        g_attempted = true;
        g_result = hook(instance);
    }
    return g_result;
}

std::size_t OpenXRRuntime::snapshot(std::array<LocatedSpace, kMaxSpaces>& out) {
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

RuntimeHookResult OpenXRRuntime::hook(XrInstance instance) {
    if (instance == nullptr) {
        return { false, "UEVR has no XrInstance" };
    }
    std::string message{};
    const HMODULE runtime = find_runtime(&message);
    const PFN_xrGetInstanceProcAddr get_proc_addr = runtime != nullptr ? negotiate(runtime, &message) : nullptr;
    if (get_proc_addr == nullptr) {
        return { false, message };
    }
    const std::string runtime_name = file_name(runtime);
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

XrResult OpenXRRuntime::detour(XrSpace space, XrSpace base_space, XrTime time, XrSpaceLocation* location) {
    const XrResult result = g_original(space, base_space, time, location);
    if (result >= 0 && location != nullptr) {
        record(space, base_space, *location);
    }
    return result;
}

// Updates the space's entry, or replaces the one updated longest ago.
void OpenXRRuntime::record(XrSpace space, XrSpace base_space, const XrSpaceLocation& location) {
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
