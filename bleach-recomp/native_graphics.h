#ifndef BLEACH_NATIVE_GRAPHICS_H
#define BLEACH_NATIVE_GRAPHICS_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Title-owned graphics policy. Program identities are hashes of decoded
 * fragment structure, independent of guest addresses and dynamic uniforms.
 * Run104's complete pass audit identifies the seven-tap final softening pass:
 * centre RGB * c8.z + six ring samples * (c0.y * c3.x).
 * It runs after depth-of-field/bloom and before the UI. No prior frame is read.
 * Off removes that legacy softening; scaled preserves its weights but measures
 * its radius in physical pixels; original preserves every original bit. */
#define BLEACH_FINAL_SOFTEN_PROGRAM UINT64_C(0x3581976ddf1ea736)
#define BLEACH_SCENE_RESOLVE_PROGRAM UINT64_C(0xd79b8553b8397edb)
#define BLEACH_DOF_BLOOM_PROGRAM UINT64_C(0xb07a4f581f646a13)
enum bleach_final_filter_mode { BLEACH_FILTER_OFF, BLEACH_FILTER_SCALED, BLEACH_FILTER_ORIGINAL };
static enum bleach_final_filter_mode bleach_final_filter = BLEACH_FILTER_OFF;
static bool bleach_native_scene_resolve = true;
static bool bleach_dof = true;
/* The original shader reads six points on a hexagon. In Episode 6 those
 * points can be 18.6 physical pixels from the centre at 4K. Integrate over
 * the aperture at high resolution using three rings of equal-area samples. Each
 * sample has an opposite partner, so the kernel has zero displacement.
 * The game still sets the radius, per-pixel focus mask and bloom intensity. */
static const char* bleach_graphics_shader(uint64_t program,float scale,uint32_t vectors) {
    if (program!=BLEACH_DOF_BLOOM_PROGRAM || vectors!=9 || scale<=1 || !bleach_dof)
        return nullptr;
    return R"hlsl(
Texture2D scene : register(t0);
Texture2D bloom : register(t1);
SamplerState scene_sampler : register(s0);
SamplerState bloom_sampler : register(s1);
cbuffer Settings : register(b1) { float4 c[9]; };
// Match the generated vertex shader's semantic order and register slots.
struct PixelInput {
    float4 position : SV_POSITION; float4 col0 : COLOR0; float4 col1 : COLOR1;
    float4 fog : FOG; float4 tc0 : TEXCOORD0;
};
float4 main(PixelInput input) : SV_Target0 {
    float2 uv = input.tc0.xy;
    float4 centre = scene.SampleLevel(scene_sampler,uv,0);
    float radius = centre.a*c[0].w;
    float3 color = centre.rgb;
    if (abs(radius)>0.0001) {
        float2 axisX = c[1].xy*radius;
        float2 axisY = (c[4].xy-0.5*c[1].xy)*(1.15470054*radius);
        float3 sum = 0;
        // 4, 8 and 12 samples in annuli covering 4/24, 8/24 and
        // 12/24 of the disk. Stagger their angles to avoid radial spokes.
        [unroll] for (int ring=0; ring<3; ++ring) {
            const int count=4*(ring+1);
            float r=sqrt((ring*ring+2*ring+1.0)/12.0);
            [unroll] for (int i=0; i<12; ++i) {
                if (i<count) {
                    float angle=(i+0.381966*ring)*6.28318531/count;
                    float2 delta=r*(cos(angle)*axisX+sin(angle)*axisY);
                    float4 tap=scene.SampleLevel(scene_sampler,uv+delta,0);
                    sum+=tap.a*(tap.rgb-centre.rgb);
                }
            }
        }
        color+=centre.a*(sum/24.0);
    }
    return float4(color*(6.0*c[8].x)+bloom.SampleLevel(bloom_sampler,uv,0).rgb,c[7].x);
}
)hlsl";
}
static float bleach_graphics_read(const uint32_t* words, unsigned i) {
    float value; memcpy(&value,words+i,sizeof(value)); return value;
}
static void bleach_graphics_write(uint32_t* words,unsigned i,float value) {
    memcpy(words+i,&value,sizeof(value));
}
static int bleach_graphics_transform(uint64_t program,float scale,uint32_t* words,
    uint32_t vectors,enum bleach_final_filter_mode mode) {
    if (program != BLEACH_FINAL_SOFTEN_PROGRAM || vectors != 9 || !scale || scale>4 ||
        mode==BLEACH_FILTER_ORIGINAL) return 0;
    if (mode==BLEACH_FILTER_SCALED) {
        if (scale==1) return 0;
        /* c0.x is the radius. The six offsets and all blend weights remain
         * the original values; changing this one physical unit is sufficient. */
        bleach_graphics_write(words,0,bleach_graphics_read(words,0)/(float)scale);
    } else {
        bleach_graphics_write(words,0,0.0f);  /* collapse ring */
        bleach_graphics_write(words,1,0.0f);  /* zero ring weight */
        bleach_graphics_write(words,34,1.0f); /* preserve centre and exposure */
    }
    return 1;
}
/* The scene surface stores two horizontal samples per output pixel. A
 * centre-aligned bilinear read averages precisely those two samples, at any
 * render scale. The legacy two-tap offsets belonged to RSX's convolution
 * kernel, not to this native grid. Keeping them displaced the taps by up to
 * 2.16 output pixels vertically at 4K, duplicating high-contrast contours.
 * Only the two colour lookups are centred. Packed depth reconstruction,
 * depth-of-field coefficients and the bloom MRT retain their original bits.
 * The production GPU test and a same-frame scene readback verify the actual
 * coverage average; an output image size alone is not that verification. */
static int bleach_graphics_resolve(uint64_t program,uint32_t* words,uint32_t vectors,bool native) {
    if (!native || program!=BLEACH_SCENE_RESOLVE_PROGRAM || vectors!=7) return 0;
    bleach_graphics_write(words,0,0.0f);
    bleach_graphics_write(words,1,0.0f);
    bleach_graphics_write(words,6,0.0f);
    return 1;
}
static void bleach_graphics_constants(uint64_t program,float scale,uint32_t* words,uint32_t vectors) {
    /* Episode 6: six scene-color taps share radius = scene alpha * c0.w.
     * At zero radius they all read the centre. The shader still adds its
     * separate bloom texture and writes the original output alpha. */
    if (!bleach_dof && program==BLEACH_DOF_BLOOM_PROGRAM && vectors==9)
        bleach_graphics_write(words,3,0.0f);
    if (bleach_graphics_resolve(program,words,vectors,bleach_native_scene_resolve)) {
        static bool reported;
        if (!reported) {
            fprintf(stderr,"[native-graphics] scene resolve=centred two-sample grid scale=%.1f program=%016llx\n",
                scale,(unsigned long long)program);
            reported=true;
        }
    }
    if (bleach_graphics_transform(program,scale,words,vectors,bleach_final_filter)) {
        static bool reported;
        if (!reported) {
            fprintf(stderr,"[native-graphics] final filter=%s scale=%.1f program=%016llx\n",
                bleach_final_filter==BLEACH_FILTER_OFF ? "off" : "scaled",scale,
                (unsigned long long)program);
            reported=true;
        }
    }
}
static void bleach_graphics_init(void) {
    const char* dof=getenv("BLEACH_DOF");
    bleach_dof=!(dof && !strcmp(dof,"off"));
    const char* resolve=getenv("BLEACH_SCENE_RESOLVE");
    bleach_native_scene_resolve=!(resolve && !strcmp(resolve,"legacy"));
    const char* mode=getenv("BLEACH_FINAL_FILTER");
    if (mode && !strcmp(mode,"original")) bleach_final_filter=BLEACH_FILTER_ORIGINAL;
    else if (mode && !strcmp(mode,"scaled")) bleach_final_filter=BLEACH_FILTER_SCALED;
    else bleach_final_filter=BLEACH_FILTER_OFF;
}
#endif
