#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "temporal.h"
#include "providers.h"
#include "motion.h"
#include "geometry_velocity.h"
#include "midpoint.h"
#include "../rsx_vertex_compact.h"
#include "runtime_files.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <atomic>
#include <cstdlib>
namespace temporal {
std::wstring runtimeDir;
HMODULE loadRuntime(const wchar_t *file) {
    auto path = runtimeDir + L"\\" + file;
    auto lib = LoadLibraryExW(path.c_str(), nullptr,
                              LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib)
        fprintf(stderr, "[framegen] cannot load %ls (Windows %lu)\n", path.c_str(), GetLastError());
    return lib;
}
void nvRendering();
namespace {
enum Mode { Off, FSR, DLSS };
Mode mode, started;
ID3D12Device *device;
ID3D12PipelineState *pipeline;
ID3D12RootSignature *root;
struct Slot {
    ID3D12Resource *depth{}, *motion{}, *hud{};
    ID3D12DescriptorHeap *heap{};
};
Slot slots[3];
GeometryVelocity geometry;
MidpointPass midpoint;
struct MidpointFrame { UINT64 id; Matrix toOld, toNew; };
MidpointFrame midpointFrames[3]{};
Matrix drawClip;
UINT frame = 1, w, h, displayW, displayH, depthW, depthH;
bool captured, history, failed;
std::atomic<int> titleState{}, outputTenths{};
std::atomic<UINT64> lastSourcePresent{};
struct Sample {
    ULONGLONG time;
    unsigned count;
};
Sample samples[52]{};
unsigned sampleIndex, sampleCount, counter;
void recordRate(unsigned value) {
    ULONGLONG now = GetTickCount64();
    if (sampleCount && now - samples[(sampleIndex + 51) % 52].time < 100)
        return;
    samples[sampleIndex] = {now, value};
    sampleIndex = (sampleIndex + 1) % 52;
    sampleCount = std::min(sampleCount + 1, 52u);
    while (sampleCount > 1 && now - samples[(sampleIndex + 52 - sampleCount) % 52].time > 5000)
        --sampleCount;
    auto oldest = samples[(sampleIndex + 52 - sampleCount) % 52];
    if (now > oldest.time)
        outputTenths.store(int(10000ull * (value - oldest.count) / (now - oldest.time)),
                           std::memory_order_relaxed);
}
Camera previous{};
struct Candidate {
    Matrix matrix;
    unsigned count;
};
Candidate candidates[64];
unsigned count;
LARGE_INTEGER last{}, frequency{};
template <class T> void release(T *&p) {
    if (p)
        p->Release();
    p = nullptr;
}
constexpr auto srv = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
void barrier(ID3D12GraphicsCommandList *cmd, ID3D12Resource *res, D3D12_RESOURCE_STATES before,
             D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {res, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    cmd->ResourceBarrier(1, &b);
}
bool texture(UINT width, UINT height, DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags, ID3D12Resource **out) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = flags;
    return SUCCEEDED(
        device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, srv, nullptr, IID_PPV_ARGS(out)));
}
bool createResources() {
    D3D12_DESCRIPTOR_RANGE ranges[2] = {{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0},
                                        {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 0, 0, 1}};
    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[0].DescriptorTable = {2, ranges};
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[1].Constants = {0, 0, 21};
    D3D12_ROOT_SIGNATURE_DESC rd{2, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *sig = nullptr, *code = nullptr, *diag = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, nullptr);
    if (SUCCEEDED(hr))
        hr = device->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(),
                                         IID_PPV_ARGS(&root));
    release(sig);
    if (SUCCEEDED(hr))
        hr = D3DCompile(motionShader, strlen(motionShader), "temporal motion", nullptr, nullptr, "main",
                        "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &diag);
    if (FAILED(hr) && diag)
        fprintf(stderr, "[framegen] %s\n", (char *)diag->GetBufferPointer());
    release(diag);
    if (SUCCEEDED(hr)) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root;
        pd.CS = {code->GetBufferPointer(), code->GetBufferSize()};
        hr = device->CreateComputePipelineState(&pd, IID_PPV_ARGS(&pipeline));
    }
    release(code);
    if (FAILED(hr))
        return false;
    for (auto &s : slots) {
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4,
                                      D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        if (FAILED(device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&s.heap))) ||
            !texture(w, h, DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, &s.depth) ||
            !texture(w, h, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_FLAGS(D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET), &s.motion) ||
            !texture(displayW, displayH, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET,
                     &s.hud))
            return false;
    }
    return geometry.init(device);
}
void compute(ID3D12GraphicsCommandList *cmd, ID3D12Resource *depth, Slot &current,
             const Matrix &transform, bool reset) {
    auto handle = current.heap->GetCPUDescriptorHandleForHeapStart();
    UINT inc = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    sd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    device->CreateShaderResourceView(depth, &sd, handle);
    handle.ptr += inc;
    for (auto tex : {current.depth, current.motion}) {
        device->CreateUnorderedAccessView(tex, nullptr, nullptr, handle);
        handle.ptr += inc;
    }
    device->CreateShaderResourceView(current.depth, nullptr, handle);
    barrier(cmd, depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, srv);
    for (auto tex : {current.depth, current.motion})
        barrier(cmd, tex, srv, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    cmd->SetDescriptorHeaps(1, &current.heap);
    cmd->SetPipelineState(pipeline);
    cmd->SetComputeRootSignature(root);
    cmd->SetComputeRootDescriptorTable(0, current.heap->GetGPUDescriptorHandleForHeapStart());
    struct {
        Matrix transform;
        UINT w, h, dw, dh, reset;
    } constants{transform, w, h, depthW, depthH, reset};
    cmd->SetComputeRoot32BitConstants(1, 21, &constants, 0);
    cmd->Dispatch((w + 7) / 8, (h + 7) / 8, 1);
    for (auto tex : {current.depth, current.motion})
        barrier(cmd, tex, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, srv);
    barrier(cmd, depth, srv, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    if (!reset) {
        auto depthSRV = current.heap->GetGPUDescriptorHandleForHeapStart();
        depthSRV.ptr += 3 * inc;
        barrier(cmd, current.depth, srv, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        barrier(cmd, current.motion, srv, D3D12_RESOURCE_STATE_RENDER_TARGET);
        bool ok = geometry.render(device, cmd, frame % 3, current.motion, depthSRV, w, h, depthW, depthH);
        barrier(cmd, current.motion, D3D12_RESOURCE_STATE_RENDER_TARGET, srv);
        barrier(cmd, current.depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, srv);
        if (!ok) fprintf(stderr,"[framegen] mesh upload unavailable for frame %u\n", frame);
    }
}
} // namespace
} // namespace temporal
using namespace temporal;
void fg_start() {
    const char *value = getenv("BLEACH_FRAMEGEN");
    if (!value || (strcmp(value, "fsr") && strcmp(value, "dlss")))
        return;
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(nullptr, path, 32768);
    if (!n || n == 32768)
        return;
    runtimeDir.assign(path, n);
    runtimeDir.resize(runtimeDir.find_last_of(L"\\/"));
    runtimeDir += L"\\framegen";
    wchar_t shared[32768];
    DWORD length = GetEnvironmentVariableW(L"BLEACH_FRAMEGEN_DIR", shared, 32768);
    if (length > 0 && length < 32768)
        runtimeDir.assign(shared, length);
    started = !strcmp(value, "fsr") ? FSR : DLSS;
    bool loaded = verifyRuntime(runtimeDir, started == FSR) && (started == FSR ? amdStart() : nvStart());
    mode = loaded ? started : Off;
    titleState = mode ? 1 : -1;
    fprintf(stderr, "[framegen] request=%s runtime=%s\n", value, mode ? "loaded" : "unavailable");
    QueryPerformanceFrequency(&frequency);
}
int fg_requested() { return mode != Off && !failed; }
void fg_device(ID3D12Device **dev, IDXGIFactory4 **factory) {
    if (mode == DLSS && !nvDevice(dev, factory)) {
        mode = Off;
        titleState = -1;
    }
    device = *dev;
}
IDXGISwapChain1 *fg_swap(ID3D12Device *dev, IDXGIFactory4 *factory, ID3D12CommandQueue *queue, HWND hwnd,
                         DXGI_SWAP_CHAIN_DESC1 *desc) {
    if (!mode)
        return nullptr;
    displayW = desc->Width;
    displayH = desc->Height;
    w = displayW;
    h = displayH;
    if (!createResources()) {
        fprintf(stderr, "[framegen] temporal resources unavailable\n");
        mode = Off;
        titleState = -1;
        return nullptr;
    }
    if (mode == FSR) {
        if (desc->Format == DXGI_FORMAT_R8G8B8A8_UNORM && !midpoint.init(dev,w,h,desc->Format)) {
            fprintf(stderr,"[framegen] midpoint resources unavailable\n");
            midpoint = {};
        }
        auto p = amdSwap(dev, factory, queue, hwnd, desc);
        if (!p) {
            mode = Off;
            titleState = -1;
        }
        return p;
    }
    nvBegin(frame);
    return nullptr;
}
void fg_camera(const float rows[16], const float xf[8], int sceneCamera) {
    if (mode == DLSS)
        nvRendering();
    Matrix m{};
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            m.m[r][c] = r == 3 ? rows[12 + c] : rows[r * 4 + c] * xf[r] + rows[12 + c] * xf[4 + r];
    drawClip = m;
    if (!sceneCamera || dot(m.m[3], m.m[3]) < .00001f)
        return;
    for (unsigned i = 0; i < count; ++i)
        if (!memcmp(&candidates[i].matrix, &m, sizeof(m))) {
            candidates[i].count++;
            return;
        }
    if (count < 64)
        candidates[count++] = {m, 1};
}
void fg_mesh(unsigned uv, UINT64 program, UINT64 texture, const unsigned char* pos, unsigned stride,
             unsigned first, unsigned length, const unsigned* indices, unsigned n) {
    geometry.history.record({uv,program,texture},drawClip,pos,stride,first,length,indices,n);
}
void fg_outline(const float rows[16], const float xf[8], const float viewNormalRows[8],
                const float amount[4], float blend, const unsigned char* positions, unsigned positionStride,
                const unsigned char* normals, unsigned normalStride, unsigned first, unsigned length,
                const unsigned* indices, unsigned count) {
    OutlineTransform transform{};
    memcpy(transform.raw.m, rows, sizeof(transform.raw.m));
    memcpy(transform.viewNormal, viewNormalRows, sizeof(transform.viewNormal));
    memcpy(transform.viewport, xf, sizeof(transform.viewport));
    memcpy(transform.amount, amount, sizeof(transform.amount));
    transform.blend = blend;
    geometry.outlines.record(first, length, indices, count, [&](unsigned i) {
        float p[4], n[4];
        rsx_vertex_decode_element(RSX_VTX_TYPE_FLOAT, 3, positions + size_t(i) * positionStride, p);
        rsx_vertex_decode_element(RSX_VTX_TYPE_CMP32, 1, normals + size_t(i) * normalStride, n);
        return transform.project(p,n);
    });
}
ID3D12Resource *fg_scene_target() { return slots[frame % 3].hud; }
void fg_scene_resampled(int valid) { captured = valid != 0; }
int fg_capture(ID3D12GraphicsCommandList *cmd, ID3D12Resource *color) {
    auto desc = color->GetDesc();
    if (desc.Width != displayW || desc.Height != displayH ||
        (desc.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS && desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM))
        return 0;
    auto hud = slots[frame % 3].hud;
    barrier(cmd, color, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    barrier(cmd, hud, srv, D3D12_RESOURCE_STATE_COPY_DEST);
    cmd->CopyResource(hud, color);
    barrier(cmd, hud, D3D12_RESOURCE_STATE_COPY_DEST, srv);
    barrier(cmd, color, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    captured = true;
    return 1;
}
void fg_native_only() {
    lastSourcePresent.store(0, std::memory_order_release);
    if (mode == FSR)
        amdOff();
    else if (mode == DLSS)
        nvOff();
    if (mode)
        titleState = failed ? -1 : 1;
    history = false;
    sampleCount = 0;
    outputTenths = 0;
}
void fg_prepare(ID3D12GraphicsCommandList *cmd, ID3D12Resource *depth) {
    Camera cameraNow{};
    unsigned votes = 0;
    for (unsigned i = 0; i < count; ++i)
        if (candidates[i].count > votes) {
            Camera c{};
            if (camera(candidates[i].matrix, c)) {
                votes = candidates[i].count;
                cameraNow = c;
            }
        }
    if (!(frame % 180))
        fprintf(stderr, "[framegen] frame=%u hud=%d depth=%d camera=%u/%u\n", frame, captured,
                depth != nullptr, votes, count);
    if (!captured || !depth || !votes || failed) {
        fg_native_only();
        return;
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float ms = last.QuadPart ? float(1000. * (now.QuadPart - last.QuadPart) / frequency.QuadPart) : 0;
    last = now;
    float distance[3];
    for (int i = 0; i < 3; ++i)
        distance[i] = cameraNow.position[i] - previous.position[i];
    bool reset = !history || ms > 100 || dot(cameraNow.forward, previous.forward) < .85f ||
                 dot(distance, distance) > cameraNow.nearZ * cameraNow.nearZ * 10000.f ||
                 std::abs(cameraNow.fov - previous.fov) > .18f;
    if (reset)
        previous = cameraNow;
    auto toPrev = product(previous.clip, cameraNow.inverseClip),
         fromPrev = product(cameraNow.clip, previous.inverseClip);
    auto &slot = slots[frame % 3];
    auto dd = depth->GetDesc();
    depthW = (UINT)dd.Width;
    depthH = dd.Height;
    compute(cmd, depth, slot, toPrev, reset);
    if (mode == FSR)
        midpointFrames[frame % 3] = {reset ? 0ull : UINT64(frame), toPrev, fromPrev};
    Inputs in{slot.depth, slot.motion, slot.hud, w,     h,  displayW, displayH,
              cameraNow,  toPrev,      fromPrev, frame, ms, reset};
    if (!(mode == FSR ? amdPrepare(cmd, in) : nvPrepare(cmd, in))) {
        failed = true;
        fg_native_only();
    } else {
        previous = cameraNow;
        history = true;
        titleState = mode == FSR ? 2 : 3;
    }
}
// With async workloads disabled, FidelityFX records this callback during Present
// on the game queue. The source slots and geometry upload are still live.
void temporal::amdMidpoint(UINT64 id, ID3D12GraphicsCommandList* cmd, ID3D12Resource* output, ID3D12Resource* withHud) {
    unsigned s = unsigned(id % 3);
    const auto& f = midpointFrames[s];
    if (!midpoint.surface || !id || f.id != id || !output || !withHud || !geometry.indexView[s].SizeInBytes) return;
    if (
        cmd->GetType() != D3D12_COMMAND_LIST_TYPE_DIRECT ||
        !(output->GetDesc().Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) ||
        (withHud->GetDesc().Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)) {
        static bool warned = false;
        if (!warned) {
            fprintf(stderr,"[framegen] FSR midpoint unavailable: queue=%u flags=%u/%u\n",
                    unsigned(cmd->GetType()),unsigned(output->GetDesc().Flags),unsigned(withHud->GetDesc().Flags));
            warned = true;
        }
        return;
    }
    auto& old = slots[(s+2)%3];
    auto& cur = slots[s];
    ID3D12Resource* tex[] = {old.hud,cur.hud,old.depth,cur.depth,withHud};
    constexpr auto ps = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    for (unsigned i=0;i<5;i++) barrier(cmd,tex[i],i==4?D3D12_RESOURCE_STATE_PRESENT:srv,ps);
    barrier(cmd,output,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_RENDER_TARGET);
    static bool announced = false;
    if (!announced) {
        fprintf(stderr,"[framegen] FSR midpoint geometry active\n");
        announced = true;
    }
    midpoint.draw(device,cmd,s,output,tex,f.toOld,f.toNew,geometry.vertexView[s],geometry.indexView[s]);
    barrier(cmd,output,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    for (unsigned i=0;i<5;i++) barrier(cmd,tex[i],ps,i==4?D3D12_RESOURCE_STATE_PRESENT:srv);
}
void fg_title(char *out, unsigned size) {
    if (!size)
        return;
    const int status = titleState.load(), rate = outputTenths.load();
    out[0] = 0;
    if (status < 0)
        snprintf(out, size, " | FG unavailable");
    if (status == 1)
        snprintf(out, size, " | FG standby");
    if (status == 2)
        snprintf(out, size, " | FSR +%.1f generated/s", rate / 10.);
    if (status == 3)
        snprintf(out, size, " | DLSS %.1f presented/s", rate / 10.);
}
UINT64 fg_last_source_present_qpc() {
    return lastSourcePresent.load(std::memory_order_acquire);
}
int fg_provider_paces() {
    return (mode == FSR && history) || (mode == DLSS && nvPaces());
}
void fg_before_present() {
    if (mode == DLSS)
        nvMarker(true);
}
void fg_presented(HRESULT result) {
    if (!mode)
        return;
    if (result == S_OK && history) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        lastSourcePresent.store(now.QuadPart, std::memory_order_release);
    }
    if (mode == DLSS) {
        nvMarker(false);
        if (result == S_OK && history) {
            counter += nvPresented();
            recordRate(counter);
        }
    } else if (result == S_OK && history) {
        recordRate(amdGenerated());
    }
    geometry.history.finish(history && result == S_OK);
    geometry.outlines.finish(history && result == S_OK);
    captured = false;
    count = 0;
    ++frame;
    if (result != S_OK)
        fg_native_only();
    if (mode == DLSS)
        nvBegin(frame);
}
void fg_drain() {
    fg_native_only();
    if (started == FSR)
        amdDrain();
}
void fg_shutdown() {
    lastSourcePresent.store(0, std::memory_order_release);
    if (started == DLSS)
        nvShutdown();
    if (started == FSR)
        amdShutdown();
    for (auto &s : slots) {
        release(s.heap);
        release(s.motion);
        release(s.depth);
        release(s.hud);
    }
    midpoint = {};
    for (auto& f : midpointFrames) f = {};
    geometry = {};
    release(pipeline);
    release(root);
    device = nullptr;
    history = captured = failed = false;
    count = 0;
    last = {};
    frame = 1;
    started = mode = Off;
    sampleCount = counter = 0;
    titleState = outputTenths = 0;
}
