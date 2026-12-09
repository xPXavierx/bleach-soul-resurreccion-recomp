#pragma once
#include "camera.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <string>
namespace temporal {
struct Inputs {
    ID3D12Resource *depth, *motion, *color;
    UINT w, h, displayW, displayH;
    const Camera &camera;
    Matrix toPrevious, fromPrevious;
    UINT frame;
    float ms;
    bool reset;
};
HMODULE loadRuntime(const wchar_t *filename);
extern std::wstring runtimeDir;
bool amdStart();
IDXGISwapChain1 *amdSwap(ID3D12Device *, IDXGIFactory4 *, ID3D12CommandQueue *, HWND,
                         DXGI_SWAP_CHAIN_DESC1 *);
bool amdPrepare(ID3D12GraphicsCommandList *, const Inputs &);
unsigned amdGenerated();
void amdMidpoint(UINT64 frame, ID3D12GraphicsCommandList*, ID3D12Resource* output, ID3D12Resource* withHud);
void amdOff();
void amdDrain();
void amdShutdown();
bool nvStart();
bool nvDevice(ID3D12Device **, IDXGIFactory4 **);
void nvBegin(UINT);
bool nvPrepare(ID3D12GraphicsCommandList *, const Inputs &);
void nvOff();
bool nvPaces();
void nvMarker(bool beforePresent);
unsigned nvPresented();
void nvShutdown();
} // namespace temporal
