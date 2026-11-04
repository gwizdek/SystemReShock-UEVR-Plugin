#include "openxr_runtime_module.hpp"

#include <psapi.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <vector>

using namespace openxr;

namespace {

constexpr const char* kNegotiateExport = "xrNegotiateLoaderRuntimeInterface";
constexpr std::size_t kMaxModules = 1024;
constexpr DWORD kMaxPath = 1024;

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string after_last_separator(const std::string& path) {
    const std::size_t separator = path.find_last_of("\\/");
    return separator == std::string::npos ? path : path.substr(separator + 1);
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
        names += (names.empty() ? "" : ", ") + OpenXRRuntimeModule::file_name(module);
    }
    return names;
}

} // namespace

HMODULE OpenXRRuntimeModule::find(std::string* message) {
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

PFN_xrGetInstanceProcAddr OpenXRRuntimeModule::negotiate(HMODULE runtime, std::string* message) {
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

std::string OpenXRRuntimeModule::file_name(HMODULE module) {
    char path[kMaxPath]{};
    GetModuleFileNameA(module, path, kMaxPath);
    return after_last_separator(path);
}

std::string OpenXRRuntimeModule::active_runtime_file_name() {
    const std::string manifest = manifest_path();
    return manifest.empty() ? std::string{} : after_last_separator(library_path_in(manifest));
}

// The manifest the OpenXR loader uses: XR_RUNTIME_JSON when set, else the system's active runtime.
std::string OpenXRRuntimeModule::manifest_path() {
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
std::string OpenXRRuntimeModule::library_path_in(const std::string& manifest) {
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
