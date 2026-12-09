#pragma once
#include "outline_motion.h"
#include <wrl/client.h>
#include <d3dcompiler.h>
namespace temporal {
using Microsoft::WRL::ComPtr;
struct GeometryUpload {
    ComPtr<ID3D12Resource> buffer;
    unsigned char *mapped = nullptr;
    size_t capacity = 0;
    bool ensure(ID3D12Device *device, size_t bytes) {
        if (bytes <= capacity)
            return true;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = (bytes + 65535) & ~UINT64_C(65535);
        desc.Height = 1;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        desc.SampleDesc.Count = 1;
        ComPtr<ID3D12Resource> replacement;
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                   IID_PPV_ARGS(&replacement))))
            return false;
        D3D12_RANGE noRead{};
        unsigned char *dest = nullptr;
        if (FAILED(replacement->Map(0, &noRead, reinterpret_cast<void **>(&dest))))
            return false;
        buffer = std::move(replacement);
        mapped = dest;
        capacity = (size_t)desc.Width;
        return true;
    }
};
struct GeometryVelocity {
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12DescriptorHeap> targets;
    UINT step = 0;
    GeometryUpload uploads[3];
    D3D12_VERTEX_BUFFER_VIEW vertexView[3]{};
    D3D12_INDEX_BUFFER_VIEW indexView[3]{};
    MotionHistory history;
    OutlineHistory outlines;
    std::vector<MotionVertex> vertices;
    std::vector<unsigned> indices;
    bool init(ID3D12Device *dev) {
        static const char shader[] = R"(
            Texture2D<float> sceneDepth : register(t0);
            cbuffer Extent : register(b0){float2 inverseExtent;float2 depthSampleOffset;}
            struct V {float4 p:SV_Position;float4 previous:TEXCOORD0;};
            V vs(float4 p:POSITION0,float4 old:POSITION1){V o;o.p=p;o.previous=old;return o;}
            float2 ps(V i):SV_Target {
                float difference=abs(sceneDepth.Load(int3(int2(i.p.xy),0))-i.p.z);
                // Allow subpixel raster precision differences at the same depth sample.
                float tolerance=clamp(abs(ddx(i.p.z))*.5+abs(ddy(i.p.z))*.5,2e-7,2e-5);
                if(difference>tolerance || i.previous.w<=0.00001)discard;
                float2 previous=i.previous.xy/i.previous.w*float2(.5,-.5)+.5;
                float2 motion=previous-(i.p.xy+depthSampleOffset)*inverseExtent;
                if(any(abs(motion)>.25))discard;
                return motion;
            })";
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
        D3D12_ROOT_PARAMETER p[2]{};
        p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p[0].DescriptorTable = {1, &range};
        p[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        p[1].Constants = {0, 0, 4};
        p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd{2, p, 0, nullptr,
                                     D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> sig, vs, ps, err;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) ||
            FAILED(dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(),
                                            IID_PPV_ARGS(&root))))
            return false;
        for (int i = 0; i < 2; i++) {
            auto blob = i ? ps.GetAddressOf() : vs.GetAddressOf();
            if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "geometry velocity", nullptr, nullptr,
                                  i ? "ps" : "vs", i ? "ps_5_0" : "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  blob, err.ReleaseAndGetAddressOf()))) {
                if (err)
                    fprintf(stderr, "[framegen] geometry shader: %s\n", (char *)err->GetBufferPointer());
                return false;
            }
        }
        D3D12_INPUT_ELEMENT_DESC input[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0,
                                             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
                                            {"POSITION", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16,
                                             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root.Get();
        pd.InputLayout = {input, 2};
        pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        pd.SampleMask = UINT_MAX;
        pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pd.RasterizerState.DepthClipEnable = TRUE;
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pd.NumRenderTargets = 1;
        pd.RTVFormats[0] = DXGI_FORMAT_R16G16_FLOAT;
        pd.SampleDesc.Count = 1;
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        step = dev->GetDescriptorHandleIncrementSize(hd.Type);
        return SUCCEEDED(dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&pipeline))) &&
               SUCCEEDED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&targets)));
    }
    bool render(ID3D12Device *dev, ID3D12GraphicsCommandList *list, unsigned slot, ID3D12Resource *motion,
                D3D12_GPU_DESCRIPTOR_HANDLE depth, UINT w, UINT h, UINT depthW, UINT depthH) {
        indexView[slot] = {};
        history.build(vertices, indices);
        outlines.append(vertices, indices);
        if (indices.empty())
            return true;
        size_t vb = vertices.size() * sizeof(MotionVertex), ib = indices.size() * sizeof(unsigned);
        auto &data = uploads[slot];
        if (!data.ensure(dev, vb + ib))
            return false;
        memcpy(data.mapped, vertices.data(), vb);
        memcpy(data.mapped + vb, indices.data(), ib);
        auto address = data.buffer->GetGPUVirtualAddress();
        D3D12_VERTEX_BUFFER_VIEW v{address, UINT(vb), sizeof(MotionVertex)};
        D3D12_INDEX_BUFFER_VIEW i{address + vb, UINT(ib), DXGI_FORMAT_R32_UINT};
        vertexView[slot] = v;
        indexView[slot] = i;
        auto rtv = targets->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += slot * step;
        dev->CreateRenderTargetView(motion, nullptr, rtv);
        const float offsetX = depthSampleOffset(depthW, w), offsetY = depthSampleOffset(depthH, h);
        D3D12_VIEWPORT viewport{-offsetX, -offsetY, float(w), float(h), 0, 1};
        D3D12_RECT scissor{0, 0, LONG(w), LONG(h)};
        list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        list->SetGraphicsRootSignature(root.Get());
        list->SetPipelineState(pipeline.Get());
        list->SetGraphicsRootDescriptorTable(0, depth);
        const float sampling[4] = {1.f / w, 1.f / h, offsetX, offsetY};
        list->SetGraphicsRoot32BitConstants(1, 4, sampling, 0);
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        list->IASetVertexBuffers(0, 1, &v);
        list->IASetIndexBuffer(&i);
        list->DrawIndexedInstanced((UINT)indices.size(), 1, 0, 0, 0);
        return true;
    }
};
} // namespace temporal
