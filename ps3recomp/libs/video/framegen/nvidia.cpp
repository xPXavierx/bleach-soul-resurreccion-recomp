#include "providers.h"
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "vendor/streamline/sl.h"
#include "vendor/streamline/sl_pcl.h"
#include "vendor/streamline/sl_dlss_g.h"
#include "vendor/streamline/sl_reflex.h"
namespace temporal {
namespace {
HMODULE module;
PFun_slInit *init;
PFun_slShutdown *stop;
PFun_slSetD3DDevice *setDevice;
PFun_slIsFeatureSupported *supported;
PFun_slUpgradeInterface *upgrade;
PFun_slGetFeatureFunction *feature;
PFun_slGetNewFrameToken *newFrame;
PFun_slSetConstants *constants;
PFun_slSetTagForFrame *tag;
PFun_slDLSSGSetOptions *options;
PFun_slDLSSGGetState *state;
PFun_slReflexSetOptions *reflex;
PFun_slReflexSleep *sleep;
PFun_slPCLSetMarker *marker;
sl::FrameToken *token;
sl::ViewportHandle viewport(0);
bool initialized, enabled, submitting;
unsigned intervalFrames, intervalPresented;
bool ok(sl::Result r, const char *what) {
    if (r != sl::Result::eOk)
        fprintf(stderr, "[framegen] DLSS %s code=%d\n", what, (int)r);
    return r == sl::Result::eOk;
}
template <typename T> bool core(T *&entry, const char *name) {
    entry = reinterpret_cast<T *>(GetProcAddress(module, name));
    return entry != nullptr;
}
template <typename T> bool plugin(T *&entry, sl::Feature id, const char *name) {
    void *ptr = nullptr;
    if (!ok(feature(id, name, ptr), name))
        return false;
    entry = reinterpret_cast<T *>(ptr);
    return entry != nullptr;
}
sl::float4x4 slMatrix(const Matrix &m) {
    // Streamline uses row vectors. Game and temporal compute use column vectors.
    sl::float4x4 out{};
    for (int r = 0; r < 4; ++r)
        out.row[r] = {m.m[0][r], m.m[1][r], m.m[2][r], m.m[3][r]};
    return out;
}
} // namespace
bool nvStart() {
    module = loadRuntime(L"sl.interposer.dll");
    if (!module)
        return false;
    if (!core(init, "slInit") || !core(stop, "slShutdown") || !core(setDevice, "slSetD3DDevice") ||
        !core(supported, "slIsFeatureSupported") || !core(upgrade, "slUpgradeInterface") ||
        !core(feature, "slGetFeatureFunction") || !core(newFrame, "slGetNewFrameToken") ||
        !core(constants, "slSetConstants") || !core(tag, "slSetTagForFrame"))
        return false;
    static const sl::Feature requested[] = {sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};
    sl::Preferences p{};
    const wchar_t *path = runtimeDir.c_str();
    p.pathsToPlugins = &path;
    p.numPathsToPlugins = 1;
    p.featuresToLoad = requested;
    p.numFeaturesToLoad = 3;
    p.engine = sl::EngineType::eCustom;
    p.engineVersion = "1.3";
    p.projectId = "40157ef3-59fd-44d4-b195-37bc8c535048";
    p.flags = sl::PreferenceFlags::eUseManualHooking | sl::PreferenceFlags::eUseDXGIFactoryProxy |
              sl::PreferenceFlags::eUseFrameBasedResourceTagging |
              sl::PreferenceFlags::eDisableCLStateTracking;
    initialized = ok(init(p, sl::kSDKVersion), "initialize");
    return initialized;
}
bool nvDevice(ID3D12Device **dev, IDXGIFactory4 **factory) {
    LUID luid = (*dev)->GetAdapterLuid();
    sl::AdapterInfo adapter{};
    adapter.deviceLUID = reinterpret_cast<uint8_t *>(&luid);
    adapter.deviceLUIDSizeInBytes = sizeof(luid);
    if (!ok(supported(sl::kFeatureDLSS_G, adapter), "adapter support") || !ok(setDevice(*dev), "bind device"))
        return false;
    if (!plugin(options, sl::kFeatureDLSS_G, "slDLSSGSetOptions") ||
        !plugin(state, sl::kFeatureDLSS_G, "slDLSSGGetState") ||
        !plugin(marker, sl::kFeaturePCL, "slPCLSetMarker") ||
        !plugin(reflex, sl::kFeatureReflex, "slReflexSetOptions") ||
        !plugin(sleep, sl::kFeatureReflex, "slReflexSleep"))
        return false;
    sl::ReflexOptions r{};
    r.mode = sl::ReflexMode::eLowLatency;
    if (!ok(reflex(r), "enable Reflex"))
        return false;
    if (!ok(upgrade(reinterpret_cast<void **>(factory)), "wrap factory"))
        return false;
    return ok(upgrade(reinterpret_cast<void **>(dev)), "wrap device");
}
void nvBegin(UINT id) {
    token = nullptr;
    submitting = false;
    if (!marker || !ok(newFrame(token, &id), "new frame") || !token)
        return;
    sleep(*token);
    marker(sl::PCLMarker::eSimulationStart, *token);
}
void nvRendering() {
    if (token && !submitting) {
        marker(sl::PCLMarker::eSimulationEnd, *token);
        marker(sl::PCLMarker::eRenderSubmitStart, *token);
        submitting = true;
    }
}
bool nvPrepare(ID3D12GraphicsCommandList *list, const Inputs &in) {
    if (!token)
        return false;
    if (!enabled) {
        sl::DLSSGOptions o{};
        o.mode = sl::DLSSGMode::eOn;
        o.numFramesToGenerate = 1;
        o.mvecDepthWidth = in.w;
        o.mvecDepthHeight = in.h;
        o.colorWidth = in.displayW;
        o.colorHeight = in.displayH;
        o.mvecBufferFormat = DXGI_FORMAT_R16G16_FLOAT;
        o.depthBufferFormat = DXGI_FORMAT_R32_FLOAT;
        o.hudLessBufferFormat = o.colorBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (!ok(options(viewport, o), "enable"))
            return false;
        sl::ReflexOptions pacing{};
        pacing.mode = sl::ReflexMode::eLowLatency;
        // Reflex paces real and generated frames together.
        static const unsigned outputHz = [] {
            const char *value = std::getenv("BLEACH_PRESENT_PACE_HZ");
            if (!value) return 120u; // Legacy standalone frame generation defaults to 60 real FPS.
            char *end;
            long hz = std::strtol(value, &end, 10);
            return end != value && !*end && hz >= 0 && hz <= 240 ? unsigned(hz) * 2 : 120u;
        }();
        pacing.frameLimitUs = outputHz ? 1000000u / outputHz : 0;
        if (!ok(reflex(pacing), "set output frame limit")) {
            sl::DLSSGOptions disable{};
            options(viewport, disable);
            return false;
        }
        static bool reported = false;
        if (!reported) {
            fprintf(stderr, "[framegen] DLSS Reflex output target=%u Hz frameLimitUs=%u\n", outputHz, pacing.frameLimitUs);
            reported = true;
        }
        sl::DLSSGState baseline{};
        state(viewport, baseline, nullptr);
        enabled = true;
    }
    sl::Constants c{};
    c.cameraViewToClip = slMatrix(in.camera.projection);
    c.clipToCameraView = slMatrix(in.camera.inverseProjection);
    c.clipToPrevClip = slMatrix(in.toPrevious);
    c.prevClipToClip = slMatrix(in.fromPrevious);
    auto vec = [](const float *v) { return sl::float3{v[0], v[1], v[2]}; };
    c.cameraPos = vec(in.camera.position);
    c.cameraUp = vec(in.camera.up);
    c.cameraRight = vec(in.camera.right);
    c.cameraFwd = vec(in.camera.forward);
    c.cameraNear = in.camera.nearZ;
    c.cameraFar = in.camera.farZ;
    c.cameraFOV = in.camera.fov;
    c.cameraAspectRatio = float(in.displayW) / in.displayH;
    c.jitterOffset = {0, 0};
    c.mvecScale = {1, 1};
    c.cameraMotionIncluded = sl::eTrue;
    c.depthInverted = sl::eFalse;
    c.motionVectors3D = sl::eFalse;
    c.reset = in.reset ? sl::eTrue : sl::eFalse;
    if (!ok(constants(c, *token, viewport), "camera"))
        return false;
    const auto srv = (uint32_t)D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    sl::Resource d(sl::ResourceType::eTex2d, in.depth, srv), m(sl::ResourceType::eTex2d, in.motion, srv),
        h(sl::ResourceType::eTex2d, in.color, srv);
    sl::Extent low{0, 0, in.w, in.h}, full{0, 0, in.displayW, in.displayH};
    sl::ResourceTag tags[] = {{&d, sl::kBufferTypeDepth, sl::eValidUntilPresent, &low},
                              {&m, sl::kBufferTypeMotionVectors, sl::eValidUntilPresent, &low},
                              {&h, sl::kBufferTypeHUDLessColor, sl::eValidUntilPresent, &full}};
    return ok(tag(*token, viewport, tags, 3, list), "frame inputs");
}
bool nvPaces() { return enabled; }
void nvOff() {
    if (enabled) {
        sl::DLSSGOptions o{};
        if (ok(options(viewport, o), "disable")) {
            enabled = false;
            sl::ReflexOptions pacing{};
            pacing.mode = sl::ReflexMode::eLowLatency;
            ok(reflex(pacing), "restore scene pacing");
        }
    }
}
void nvMarker(bool before) {
    if (!token)
        return;
    if (before) {
        nvRendering();
        marker(sl::PCLMarker::eRenderSubmitEnd, *token);
    }
    marker(before ? sl::PCLMarker::ePresentStart : sl::PCLMarker::ePresentEnd, *token);
}
unsigned nvPresented() {
    if (!enabled || !state)
        return 0;
    sl::DLSSGState s{};
    if (!ok(state(viewport, s, nullptr), "present count"))
        return 0;
    intervalPresented += s.numFramesActuallyPresented;
    if (++intervalFrames == 60) {
        fprintf(stderr, "[framegen] DLSS real=%u presented=%u status=0x%x\n", intervalFrames,
                intervalPresented, (unsigned)s.status);
        intervalFrames = intervalPresented = 0;
    }
    return s.numFramesActuallyPresented;
}
void nvShutdown() {
    if (initialized)
        stop();
    initialized = enabled = false;
    token = nullptr;
    marker = nullptr;
    intervalFrames = intervalPresented = 0;
    if (module)
        FreeLibrary(module);
    module = nullptr;
}
} // namespace temporal
