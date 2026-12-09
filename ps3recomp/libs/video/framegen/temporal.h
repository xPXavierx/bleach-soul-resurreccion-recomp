#pragma once
#include <dxgi1_6.h>
#include <d3d12.h>
#ifdef __cplusplus
extern "C" {
#endif
void fg_start(void);
void fg_device(ID3D12Device **dev, IDXGIFactory4 **factory);
IDXGISwapChain1 *fg_swap(ID3D12Device *dev, IDXGIFactory4 *factory, ID3D12CommandQueue *queue, HWND hwnd,
                         DXGI_SWAP_CHAIN_DESC1 *desc);
int fg_requested(void);
void fg_camera(const float rows[16], const float viewport[8], int sceneCamera);
void fg_mesh(unsigned uvAddress, UINT64 program, UINT64 texture, const unsigned char* positions,
             unsigned stride, unsigned first, unsigned length, const unsigned* indices, unsigned count);
void fg_outline(const float rows[16], const float viewport[8], const float viewNormalRows[8],
                const float amount[4], float blend, const unsigned char* positions, unsigned positionStride,
                const unsigned char* normals, unsigned normalStride, unsigned first, unsigned length,
                const unsigned* indices, unsigned count);
int fg_capture(ID3D12GraphicsCommandList *list, ID3D12Resource *scene);
ID3D12Resource *fg_scene_target(void);
void fg_scene_resampled(int valid);
void fg_prepare(ID3D12GraphicsCommandList *list, ID3D12Resource *sceneDepth);
void fg_native_only(void);
void fg_title(char *output, unsigned capacity);
int fg_provider_paces(void);
UINT64 fg_last_source_present_qpc(void);
void fg_before_present(void);
void fg_presented(HRESULT result);
void fg_drain(void);
void fg_shutdown(void);
#ifdef __cplusplus
}
#endif
