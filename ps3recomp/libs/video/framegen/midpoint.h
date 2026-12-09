#pragma once
// Repair fast skinned silhouettes in the AMD-generated image using the same
// vertex correspondence and depth surfaces that supplied its motion vectors.
namespace temporal {
struct MidpointPass {
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> surface, background;
    ComPtr<ID3D12Resource> depth;
    ComPtr<ID3D12DescriptorHeap> dsv, rtv, inputs[3];
    UINT srvStep{}, rtvStep{};
    bool init(ID3D12Device* dev, UINT w, UINT h, DXGI_FORMAT format) {
        static const char shader[] = R"(
            Texture2D<float4> oldScene:register(t0), newScene:register(t1), withHud:register(t4);
            Texture2D<float> oldDepth:register(t2), newDepth:register(t3);
            cbuffer View:register(b0) {
                row_major float4x4 toOld, toNew;
                float2 extent;
                uint drawPhase;
            }
            struct V { float4 position:SV_Position; float4 a:TEXCOORD0; float4 b:TEXCOORD1; };
            V vs(float4 b:POSITION0, float4 a:POSITION1) {
                V o; o.a=a; o.b=b; o.position=drawPhase==0?a:(drawPhase==1?b:(a+b)*.5);
                // The generated image and its optical flow are halfway between the
                // projected endpoints, including when the character approaches the camera.
                if(drawPhase==2 && min(a.w,b.w)>0.00001)
                    o.position.xyz=(a.xyz/a.w+b.xyz/b.w)*(.5*o.position.w);
                return o;
            }
            float2 uv(float4 p) { return p.xy/p.w*float2(.5,-.5)+.5; }
            bool inside(float2 p) { return all(p>=0)&&all(p<1); }
            float depthAt(float2 p,bool old) {
                int3 xy=int3(clamp(int2(p*extent),0,int2(extent)-1),0);
                return old?oldDepth.Load(xy):newDepth.Load(xy);
            }
            float4 colorAt(float2 p,bool old) {
                int3 xy=int3(clamp(int2(p*extent),0,int2(extent)-1),0);
                return old?oldScene.Load(xy):newScene.Load(xy);
            }
            float2 cameraProject(float2 p,float z,bool fromOld) {
                float4 v=float4(p*float2(2,-2)+float2(-1,1),z,1);
                float4 clip=fromOld?mul(toNew,v):mul(toOld,v);
                return clip.w>0?uv(clip):float2(-2,-2);
            }
            float4 ps(V i):SV_Target {
                if(min(i.a.w,i.b.w)<=0)discard;
                float2 a=uv(i.a), b=uv(i.b), mid=i.position.xy/extent;
                float za=i.a.z/i.a.w, zb=i.b.z/i.b.w;
                float tolA=clamp(fwidth(za)*1.5,2e-6,2e-4), tolB=clamp(fwidth(zb)*1.5,2e-6,2e-4);
                // A rigid camera pan already has a continuous game-vector field.
                float2 objectMotion=(b-cameraProject(a,za,true))*extent;
                if(dot(objectMotion,objectMotion)<4)discard;
                int3 xy=int3(int2(i.position.xy),0);
                if(any(abs(withHud.Load(xy).rgb-newScene.Load(xy).rgb)>1.5/255))discard;
                bool inA=inside(a)&&abs(depthAt(a,true)-za)<=tolA;
                bool inB=inside(b)&&abs(depthAt(b,false)-zb)<=tolB;
                if(drawPhase==2) {
                    if(!inA&&!inB)discard;
                    float dzA=depthAt(mid,true), dzB=depthAt(mid,false);
                    if(abs(dzA-dzB)<2e-5 && max(dzA,dzB)<i.position.z-3e-4)discard;
                    return float4(inB?colorAt(b,false).rgb:colorAt(a,true).rgb,1);
                }
                // Remove the endpoint silhouette only where the other real scene
                // actually sees the surface behind it. Reproject that surface
                // toward the midpoint so camera movement also moves the background.
                if((drawPhase==0&&!inA)||(drawPhase==1&&!inB))discard;
                bool fromOld=drawPhase==1;
                float2 p=mid;
                [unroll] for(uint j=0;j<2;j++){
                    if(!inside(p))discard;
                    float2 q=cameraProject(p,depthAt(p,fromOld),fromOld);
                    p=mid-(q-p)*.5;
                }
                if(!inside(p) || depthAt(p,fromOld)<=(fromOld?za:zb)+3e-4)discard;
                return float4(colorAt(p,fromOld).rgb,1);
            })";
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 0, 0, 0};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable = {1, &range};
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants = {0, 0, 35};
        D3D12_ROOT_SIGNATURE_DESC rd{2, params, 0, nullptr,
                                     D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> sig, vs, ps, err;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) ||
            FAILED(dev->CreateRootSignature(0, sig->GetBufferPointer(), sig->GetBufferSize(),
                                            IID_PPV_ARGS(&root))))
            return false;
        for (unsigned i = 0; i < 2; i++) {
            if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "FSR midpoint", nullptr, nullptr,
                                  i ? "ps" : "vs", i ? "ps_5_0" : "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  i ? ps.GetAddressOf() : vs.GetAddressOf(), err.ReleaseAndGetAddressOf()))) {
                if (err)
                    fprintf(stderr, "[framegen] midpoint shader %s\n", (char*)err->GetBufferPointer());
                return false;
            }
        }
        D3D12_INPUT_ELEMENT_DESC layout[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0,
                                              D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
                                             {"POSITION", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16,
                                              D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
        pd.pRootSignature = root.Get();
        pd.InputLayout = {layout, 2};
        pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
        pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
        pd.SampleMask = UINT_MAX;
        pd.SampleDesc.Count = 1;
        pd.NumRenderTargets = 1;
        pd.RTVFormats[0] = format;
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask =
            D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
        pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pd.RasterizerState.DepthClipEnable = TRUE;
        pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        if (FAILED(dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&background))))
            return false;
        pd.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        pd.DepthStencilState.DepthEnable = TRUE;
        pd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        pd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        if (FAILED(dev->CreateGraphicsPipelineState(&pd, IID_PPV_ARGS(&surface))))
            return false;
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC z{};
        z.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        z.Width = w;
        z.Height = h;
        z.DepthOrArraySize = z.MipLevels = z.SampleDesc.Count = 1;
        z.Format = pd.DSVFormat;
        z.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = z.Format;
        clear.DepthStencil.Depth = 1;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &z,
                                                D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear,
                                                IID_PPV_ARGS(&depth))))
            return false;
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&dsv))))
            return false;
        dev->CreateDepthStencilView(depth.Get(), nullptr, dsv->GetCPUDescriptorHandleForHeapStart());
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = 3;
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&rtv))))
            return false;
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = 5;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        for (auto& heap : inputs)
            if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap))))
                return false;
        srvStep = dev->GetDescriptorHandleIncrementSize(hd.Type);
        rtvStep = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        return true;
    }
    void draw(ID3D12Device* dev, ID3D12GraphicsCommandList* cmd, UINT slot, ID3D12Resource* output,
              ID3D12Resource* const textures[5], const Matrix& toOld, const Matrix& toNew,
              const D3D12_VERTEX_BUFFER_VIEW& vb, const D3D12_INDEX_BUFFER_VIEW& ib) {
        auto hd = inputs[slot]->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < 5; i++) {
            D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
            sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            sd.Texture2D.MipLevels = 1;
            sd.Format = i == 2 || i == 3 ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
            dev->CreateShaderResourceView(textures[i], &sd, hd);
            hd.ptr += srvStep;
        }
        auto r = rtv->GetCPUDescriptorHandleForHeapStart();
        r.ptr += slot * rtvStep;
        dev->CreateRenderTargetView(output, nullptr, r);
        auto z = dsv->GetCPUDescriptorHandleForHeapStart();
        auto desc = depth->GetDesc();
        D3D12_VIEWPORT viewport{0, 0, float(desc.Width), float(desc.Height), 0, 1};
        D3D12_RECT area{0, 0, LONG(desc.Width), LONG(desc.Height)};
        ID3D12DescriptorHeap* heap = inputs[slot].Get();
        cmd->SetDescriptorHeaps(1, &heap);
        cmd->RSSetViewports(1, &viewport);
        cmd->RSSetScissorRects(1, &area);
        cmd->SetGraphicsRootSignature(root.Get());
        cmd->SetGraphicsRootDescriptorTable(0, heap->GetGPUDescriptorHandleForHeapStart());
        cmd->SetGraphicsRoot32BitConstants(1, 16, &toOld, 0);
        cmd->SetGraphicsRoot32BitConstants(1, 16, &toNew, 16);
        float extent[] = {viewport.Width, viewport.Height};
        cmd->SetGraphicsRoot32BitConstants(1, 2, extent, 32);
        cmd->IASetVertexBuffers(0, 1, &vb);
        cmd->IASetIndexBuffer(&ib);
        cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->SetPipelineState(background.Get());
        cmd->OMSetRenderTargets(1, &r, FALSE, nullptr);
        for (UINT pass = 0; pass < 3; pass++) {
            if (pass == 2) {
                cmd->ClearDepthStencilView(z, D3D12_CLEAR_FLAG_DEPTH, 1, 0, 0, nullptr);
                cmd->SetPipelineState(surface.Get());
                cmd->OMSetRenderTargets(1, &r, FALSE, &z);
            }
            cmd->SetGraphicsRoot32BitConstant(1, pass, 34);
            cmd->DrawIndexedInstanced(ib.SizeInBytes / sizeof(unsigned), 1, 0, 0, 0);
        }
    }
};
} // namespace temporal
