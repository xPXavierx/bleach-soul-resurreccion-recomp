#pragma once
// The scene depth is sampled in the RSX sample grid. Output vectors span exactly
// one display pixel each and point from current UV to previous UV for both SDKs.
static const char motionShader[]=R"hlsl(
Texture2D<float> SceneDepth : register(t0);
RWTexture2D<float> Depth : register(u0);
RWTexture2D<float2> Velocity : register(u1);
cbuffer Frame : register(b0) {
    row_major float4x4 toPrevious;
    uint2 size, depthSize;
    uint reset;
};
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=size))return;
    uint2 samplePixel=((2u*id.xy+1u)*depthSize)/(2u*size);
    float2 uv=(samplePixel+.5)/depthSize;
    float z=SceneDepth.Load(int3(samplePixel,0));
    Depth[id.xy]=z;
    float4 p=mul(toPrevious,float4(uv*float2(2,-2)+float2(-1,1),z,1));
    float2 previous=p.xy/max(p.w,1e-6)*float2(.5,-.5)+.5;
    Velocity[id.xy]=reset || p.w<=1e-6 ? float2(0,0) : clamp(previous-uv,-1,1);
}
)hlsl";
