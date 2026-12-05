#ifndef BLEACH_NATIVE_GEOMETRY_PACK_RUNTIME_H
#define BLEACH_NATIVE_GEOMETRY_PACK_RUNTIME_H
#include "native_geometry_pack_plan.h"
#if defined(__FMA__)
static int bleach_geometry_pack_enabled(void) {
    static SPU_THREAD_LOCAL int mode=-1;
    if(mode<0){const char* e=getenv("BLEACH_NATIVE_PACK");mode=e && !strcmp(e,"1");}
    return mode;
}
static int bleach_geometry_pack_try(spu_context* ctx,void(*reference)(spu_context*)) {
    if(!bleach_geometry_pack_enabled())return 0;
    bleach_pack_plan p;
    if(!bleach_kernel_regions_enabled(ctx) || g_ps3_phase_capture || bleach_geometry_phase_observer ||
       (_mm_getcsr()&0xffc0)!=0xffc0 ||
       !bleach_pack_prepare(ctx->ls,SPU_LS_SIZE,ctx->gpr[3]._u32[0],ctx->gpr[1]._u32[0],&p))return 0;
    static SPU_THREAD_LOCAL int stride=-1;
    if(stride<0){const char* e=getenv("BLEACH_NATIVE_PACK_VERIFY");stride=e?atoi(e):0;if(stride<0)stride=0;}
    static SPU_THREAD_LOCAL unsigned calls;
    const int verify=stride && ++calls%(unsigned)stride==0;
    static SPU_THREAD_LOCAL spu_context* original;
    const unsigned fp_in=_mm_getcsr();
    if(verify) {
        if(!original)original=(spu_context*)malloc(sizeof(*original));
        if(!original)abort();memcpy(original,ctx,sizeof(*ctx));original->ls=original->ls_store;
    }
    bleach_pack_execute(ctx->ls,&p);
    ctx->gpr[3]=spu_zero();ctx->gpr[3]._u32[0]=p.destination;
    ctx->gpr[0]=spu_link(0x5E8);ctx->pc=0x5E8;g_spu_trampoline_fn=0;
    if(verify) {
        const unsigned fp_out=_mm_getcsr();_mm_setcsr(fp_in);
        const int image=(int)original->image_id;
        original->gpr[0]=spu_link(0x5E8);original->host_depth++;
        reference(original);spu_drain_call(original,0x5E8);original->host_depth--;spu_img_restore(original,image);
        const uint32_t sp=ctx->gpr[1]._u32[0];
        const int same=ctx->pc==original->pc && ctx->status==original->status &&
            ctx->host_depth==original->host_depth && ctx->image_id==original->image_id &&
            !memcmp(&ctx->gpr[0],&original->gpr[0],2*sizeof(u128)) &&
            ctx->gpr[3]._u32[0]==original->gpr[3]._u32[0] &&
            !memcmp(&ctx->gpr[80],&original->gpr[80],48*sizeof(u128)) &&
            !memcmp(ctx->ls,original->ls,sp-1280) &&
            !memcmp(ctx->ls+sp+32,original->ls+sp+32,SPU_LS_SIZE-sp-32) &&
            (_mm_getcsr()&0xffc0)==(fp_out&0xffc0) && !g_spu_trampoline_fn;
        _mm_setcsr(fp_out);g_spu_trampoline_fn=0;
        if(!same){fprintf(stderr,"[native-pack] MISMATCH count=%u stride=%u\n",p.job.vertices,p.job.stride);abort();}
    }
    return 1;
}
#else
static int bleach_geometry_pack_try(spu_context* ctx,void(*reference)(spu_context*)) {(void)ctx;(void)reference;return 0;}
#endif
#endif
