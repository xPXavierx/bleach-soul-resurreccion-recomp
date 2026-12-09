#define PLATFORM_WINDOWS 1
#include "providers.h"
#include "vendor/amd/api/include/ffx_api_loader.h"
#include "vendor/amd/framegeneration/include/ffx_framegeneration.h"
#include "vendor/amd/framegeneration/include/dx12/ffx_api_framegeneration_dx12.h"
#include <atomic>
#include <cstdio>
namespace temporal {
static HMODULE module;
static ffxFunctions api{};
static ffxContext effect{}, presenter{};
static IDXGISwapChain4 *swap;
static bool enabled;
static std::atomic<unsigned> generated{};
static unsigned real, lastGenerated;
static bool ok(ffxReturnCode_t rc, const char *where) {
    if (rc)
        fprintf(stderr, "[framegen] FSR %s code=%u\n", where, (unsigned)rc);
    return rc == 0;
}
bool amdStart() {
    module = loadRuntime(L"amd_fidelityfx_framegeneration_dx12.dll");
    if (!module)
        return false;
    ffxLoadFunctions(&api, module);
    return api.CreateContext && api.DestroyContext && api.Configure && api.Query && api.Dispatch;
}
IDXGISwapChain1 *amdSwap(ID3D12Device *dev, IDXGIFactory4 *factory, ID3D12CommandQueue *q, HWND window,
                         DXGI_SWAP_CHAIN_DESC1 *desc) {
    ffxCreateBackendDX12Desc backend{};
    backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
    backend.device = dev;
    ffxCreateContextDescFrameGenerationVersion version{};
    version.header = {FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_VERSION, &backend.header};
    version.version = FFX_FRAMEGENERATION_VERSION;
    ffxCreateContextDescFrameGeneration create{};
    create.header = {FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION, &version.header};
    create.displaySize = {desc->Width, desc->Height};
    create.maxRenderSize = create.displaySize;
    create.flags = FFX_FRAMEGENERATION_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS;
    create.backBufferFormat = ffxApiGetSurfaceFormatDX12(desc->Format);
    if (!ok(api.CreateContext(&effect, &create.header, nullptr), "create effect"))
        return nullptr;
    ffxCreateContextDescFrameGenerationSwapChainVersionDX12 scVersion{};
    scVersion.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_VERSION_DX12;
    scVersion.version = FFX_FRAMEGENERATION_SWAPCHAIN_DX12_VERSION;
    ffxCreateContextDescFrameGenerationSwapChainForHwndDX12 sc{};
    sc.header = {FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_FOR_HWND_DX12, &scVersion.header};
    sc.swapchain = &swap;
    sc.hwnd = window;
    sc.desc = desc;
    sc.dxgiFactory = factory;
    sc.gameQueue = q;
    if (!ok(api.CreateContext(&presenter, &sc.header, nullptr), "create swapchain"))
        return nullptr;
    swap->AddRef();
    return swap;
}
static ffxReturnCode_t interpolate(ffxDispatchDescFrameGeneration *desc, void *) {
    auto rc = api.Dispatch(&effect, &desc->header);
    if (!rc) {
        static bool logged = false;
        if (!logged && !desc->reset && desc->numGeneratedFrames == 1) {
            logged = true;
            fprintf(stderr,"[framegen] FSR interpolation resources output=%u present=%u\n",
                    desc->outputs[0].state,desc->presentColor.state);
        }
        if (!desc->reset && desc->numGeneratedFrames == 1 &&
            desc->outputs[0].state == FFX_API_RESOURCE_STATE_UNORDERED_ACCESS &&
            desc->presentColor.state == FFX_API_RESOURCE_STATE_PRESENT)
            amdMidpoint(desc->frameID, static_cast<ID3D12GraphicsCommandList*>(desc->commandList),
                        static_cast<ID3D12Resource*>(desc->outputs[0].resource),
                        static_cast<ID3D12Resource*>(desc->presentColor.resource));
        generated.fetch_add(desc->numGeneratedFrames, std::memory_order_relaxed);
    }
    return rc;
}
unsigned amdGenerated() { return generated.load(std::memory_order_relaxed); }
void amdOff() {
    if (!enabled)
        return;
    ffxConfigureDescFrameGeneration cfg{};
    cfg.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    cfg.swapChain = swap;
    if (ok(api.Configure(&effect, &cfg.header), "disable"))
        enabled = false;
}
bool amdPrepare(ID3D12GraphicsCommandList *list, const Inputs &in) {
    ffxDispatchDescFrameGenerationPrepareV2 prep{};
    prep.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2;
    prep.commandList = list;
    prep.frameID = in.frame;
    prep.renderSize = {in.w, in.h};
    prep.motionVectorScale = {(float)in.w, (float)in.h};
    prep.frameTimeDelta = in.ms;
    prep.reset = in.reset;
    prep.cameraNear = in.camera.nearZ;
    prep.cameraFar = in.camera.farZ;
    prep.cameraFovAngleVertical = in.camera.fov;
    prep.viewSpaceToMetersFactor = 1;
    memcpy(prep.cameraPosition, in.camera.position, 12);
    memcpy(prep.cameraUp, in.camera.up, 12);
    memcpy(prep.cameraRight, in.camera.right, 12);
    memcpy(prep.cameraForward, in.camera.forward, 12);
    prep.depth = ffxApiGetResourceDX12(in.depth);
    prep.motionVectors = ffxApiGetResourceDX12(in.motion);
    ffxConfigureDescFrameGeneration cfg{};
    cfg.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    cfg.swapChain = swap;
    cfg.frameID = in.frame;
    cfg.generationRect = {0, 0, (int)in.displayW, (int)in.displayH};
    cfg.frameGenerationEnabled = true;
    cfg.frameGenerationCallback = interpolate;
    cfg.HUDLessColor = ffxApiGetResourceDX12(in.color);
    if (!ok(api.Configure(&effect, &cfg.header), "configure"))
        return false;
    enabled = true;
    if (++real == 60) {
        unsigned total = generated.load(std::memory_order_relaxed);
        fprintf(stderr, "[framegen] FSR real=%u generated=%u frame=%u\n", real, total - lastGenerated,
                in.frame);
        lastGenerated = total;
        real = 0;
    }
    return ok(api.Dispatch(&effect, &prep.header), "prepare");
}
void amdDrain() {
    amdOff();
    if (presenter) {
        ffxDispatchDescFrameGenerationSwapChainWaitForPresentsDX12 w{};
        w.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATIONSWAPCHAIN_WAIT_FOR_PRESENTS_DX12;
        ok(api.Dispatch(&presenter, &w.header), "wait for presentation");
    }
}
void amdShutdown() {
    if (effect)
        api.DestroyContext(&effect, nullptr);
    if (presenter)
        api.DestroyContext(&presenter, nullptr);
    if (module)
        FreeLibrary(module);
    module = nullptr;
    swap = nullptr;
    enabled = false;
    generated = 0;
}
} // namespace temporal
