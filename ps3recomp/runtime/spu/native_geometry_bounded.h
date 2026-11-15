/* Exact RTZ geometry arithmetic after a batch-level magnitude proof.
 * AVX2/FMA and MXCSR RTZ/DAZ/FTZ remain caller-owned. Never use these
 * operations without the bounds below: exponent-255 SPU numbers and IEEE
 * overflow still require the ordinary integer-compatible implementation. */
#ifndef PS3_NATIVE_GEOMETRY_BOUNDED_H
#define PS3_NATIVE_GEOMETRY_BOUNDED_H
#include "native_geometry_projection.h"
#if defined(__FMA__)
static inline int ps3_geo_magnitude(u128 v,unsigned power,unsigned lanes) {
    const __m128i magnitude=_mm_and_si128(spu__x8_ld(v),_mm_set1_epi32(0x7fffffff));
    const __m128i beyond=_mm_cmpgt_epi32(magnitude,_mm_set1_epi32((127+power)<<23));
    return !((unsigned)_mm_movemask_ps(_mm_castsi128_ps(beyond))&lanes);
}
static inline u128 ps3_geo_bounded_mul(u128 a,u128 b) {
    return spu__x8_st(spu_native_fp_clean(_mm_castps_si128(
        _mm_mul_ps(_mm_castsi128_ps(spu__x8_ld(a)),_mm_castsi128_ps(spu__x8_ld(b))))));
}
static inline u128 ps3_geo_bounded_sub(u128 a,u128 b) {
    return spu__x8_st(spu_native_fp_clean(_mm_castps_si128(
        _mm_sub_ps(_mm_castsi128_ps(spu__x8_ld(a)),_mm_castsi128_ps(spu__x8_ld(b))))));
}
static inline u128 ps3_geo_bounded_madd(u128 a,u128 b,u128 c) {
    return spu__x8_st(spu_native_fp_clean(_mm_castps_si128(
        _mm_fmadd_ps(_mm_castsi128_ps(spu__x8_ld(a)),_mm_castsi128_ps(spu__x8_ld(b)),
                    _mm_castsi128_ps(spu__x8_ld(c))))));
}
/* Reject unsupported per-job constants before writing. An exceptional group
 * of four vertices retains ordinary arithmetic locally; it never forces
 * already processed groups to be recomputed. */
static int ps3_geometry_project_bounded_try(const ps3_geometry_projection_job* j) {
    if(!ps3_geo_magnitude(j->viewport_scale,16,7) ||
       !ps3_geo_magnitude(j->viewport_offset,32,7))return 0;
    u128 transform[4],last=spu_zero();last._u32[3]=0x3f800000;
    for(unsigned r=0;r<4;r++) {
        u128 t=spu_native_fp_fm(ps3_skin4_splat(j->projection[r],0),j->world_view[0]);
        t=spu_native_fp_fma(ps3_skin4_splat(j->projection[r],1),j->world_view[1],t);
        t=spu_native_fp_fma(ps3_skin4_splat(j->projection[r],2),j->world_view[2],t);
        transform[r]=spu_native_fp_fma(ps3_skin4_splat(j->projection[r],3),last,t);
        if(!ps3_geo_magnitude(transform[r],40,15))return 0;
    }
    const u128 one=spu_ilhu(0x3f80),zero=spu_zero();
    for(unsigned at=0;at<j->vertices;at+=4) {
        u128 x,y,z;
        for(unsigned k=0;k<4;k++) {
            const u128 v=ps3_skin4_load(j->positions.data+(at+k)*16);
            x._u32[k]=v._u32[0];y._u32[k]=v._u32[1];z._u32[k]=v._u32[2];
        }
        const int clip_safe=ps3_geo_magnitude(x,20,15) && ps3_geo_magnitude(y,20,15) &&
                            ps3_geo_magnitude(z,20,15);
        /* |position| <= 2^20, |transform| <= 2^40:
         * all three FMAs, including their partial results, stay below 2^62. */
        u128 clip[4],screen[3],flags=spu_zero();
        if(clip_safe)for(unsigned r=0;r<4;r++) {
            u128 t=ps3_geo_bounded_madd(x,ps3_skin4_splat(transform[r],0),ps3_skin4_splat(transform[r],3));
            t=ps3_geo_bounded_madd(y,ps3_skin4_splat(transform[r],1),t);
            clip[r]=ps3_geo_bounded_madd(z,ps3_skin4_splat(transform[r],2),t);
        }else for(unsigned r=0;r<4;r++) {
            u128 t=spu_native_fp_fma(x,ps3_skin4_splat(transform[r],0),ps3_skin4_splat(transform[r],3));
            t=spu_native_fp_fma(y,ps3_skin4_splat(transform[r],1),t);
            clip[r]=spu_native_fp_fma(z,ps3_skin4_splat(transform[r],2),t);
        }
        /* Keep the exact LUT/interpolation and exceptional reciprocal path. */
        u128 inverse=spu_fi(clip[3],spu_frest(clip[3]));
        const u128 correction=spu_native_fp_fnms(inverse,clip[3],one);
        inverse=spu_native_fp_fma(correction,inverse,inverse);
        const int screen_safe=clip_safe && ps3_geo_magnitude(inverse,40,15);
        const u128 sign=spu_and(clip[3],spu_ilhu(0x8000));
        const u128 positive_w=spu_fcgt(clip[3],zero);
        for(unsigned k=0;k<4;k++)flags._u32[k]=positive_w._u32[k]&2;
        /* Normalized <= 2^102; viewport scale <= 2^16 and offset <= 2^32
         * bound every following multiply/add below 2^119, far from overflow.
         * Every operation still cleans denormal/negative-zero outputs. */
        for(unsigned r=0;r<3;r++) {
            if(screen_safe) {
                const u128 normalized=spu_xor(ps3_geo_bounded_mul(clip[r],inverse),sign);
                screen[r]=ps3_geo_bounded_madd(normalized,ps3_skin4_splat(j->viewport_scale,r),
                                              ps3_skin4_splat(j->viewport_offset,r));
            }else {
                const u128 normalized=spu_xor(spu_native_fp_fm(clip[r],inverse),sign);
                screen[r]=spu_native_fp_fma(normalized,ps3_skin4_splat(j->viewport_scale,r),
                                           ps3_skin4_splat(j->viewport_offset,r));
            }
            const u128 hi=spu_fcgt(screen[r],ps3_skin4_splat(j->maximum,r));
            const u128 lo=spu_fcgt(ps3_skin4_splat(j->minimum,r),screen[r]);
            for(unsigned k=0;k<4;k++)flags._u32[k]|=(hi._u32[k]&(128u>>(r*2)))|
                                                                 (lo._u32[k]&(64u>>(r*2)));
        }
        for(unsigned k=0;k<4;k++) {
            u128 out=spu_zero();out._u32[0]=screen[0]._u32[k];out._u32[1]=screen[1]._u32[k];
            out._u32[2]=flags._u32[k];ps3_skin4_store(j->projected.data+(at+k)*16,out);
        }
    }
    return 1;
}
#endif
#endif
