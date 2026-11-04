#pragma once

// The few OpenXR 1.0 declarations the controller tracking hook needs, copied from openxr.h and
// openxr_loader_negotiation.h. The OpenXR ABI of these is frozen, so a full SDK is not needed.

#include <cstddef>
#include <cstdint>

namespace openxr {

using XrResult = int32_t;
using XrVersion = uint64_t;
using XrTime = int64_t;
using XrSpaceLocationFlags = uint64_t;
using XrInstance = struct XrInstance_T*;
using XrSpace = struct XrSpace_T*;

constexpr XrVersion make_version(uint64_t major, uint64_t minor, uint64_t patch) {
    return ((major & 0xffff) << 48) | ((minor & 0xffff) << 32) | (patch & 0xffffffff);
}

constexpr XrSpaceLocationFlags kOrientationValid = 0x1;
constexpr XrSpaceLocationFlags kPositionValid = 0x2;
constexpr XrSpaceLocationFlags kOrientationTracked = 0x4;
constexpr XrSpaceLocationFlags kPositionTracked = 0x8;

struct XrQuaternionf { float x, y, z, w; };
struct XrVector3f { float x, y, z; };
struct XrPosef { XrQuaternionf orientation; XrVector3f position; };

// type is XR_TYPE_SPACE_LOCATION (42).
struct XrSpaceLocation {
    int32_t type;
    void* next;
    XrSpaceLocationFlags locationFlags;
    XrPosef pose;
};

using PFN_xrVoidFunction = void (*)();
using PFN_xrGetInstanceProcAddr = XrResult (*)(XrInstance instance, const char* name, PFN_xrVoidFunction* function);
using PFN_xrLocateSpace = XrResult (*)(XrSpace space, XrSpace base_space, XrTime time, XrSpaceLocation* location);

// The loader-runtime negotiation, which every runtime DLL exports as
// xrNegotiateLoaderRuntimeInterface.
constexpr int32_t kLoaderInterfaceStructLoaderInfo = 1;
constexpr int32_t kLoaderInterfaceStructRuntimeRequest = 3;
constexpr uint32_t kLoaderInfoStructVersion = 1;
constexpr uint32_t kRuntimeInfoStructVersion = 1;
constexpr uint32_t kCurrentLoaderRuntimeVersion = 1;

struct XrNegotiateLoaderInfo {
    int32_t structType;
    uint32_t structVersion;
    size_t structSize;
    uint32_t minInterfaceVersion;
    uint32_t maxInterfaceVersion;
    XrVersion minApiVersion;
    XrVersion maxApiVersion;
};

struct XrNegotiateRuntimeRequest {
    int32_t structType;
    uint32_t structVersion;
    size_t structSize;
    uint32_t runtimeInterfaceVersion;
    XrVersion runtimeApiVersion;
    PFN_xrGetInstanceProcAddr getInstanceProcAddr;
};

using PFN_xrNegotiateLoaderRuntimeInterface =
    XrResult (*)(const XrNegotiateLoaderInfo* loader_info, XrNegotiateRuntimeRequest* runtime_request);

} // namespace openxr
