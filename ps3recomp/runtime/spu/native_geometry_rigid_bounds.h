#ifndef PS3_NATIVE_GEOMETRY_RIGID_BOUNDS_H
#define PS3_NATIVE_GEOMETRY_RIGID_BOUNDS_H
#include "native_geometry_projection.h"
#include <math.h>
#if defined(__FMA__)
/* Mesh-source bounds include SIMD padding and DAZ semantics. Reuse requires
 * exact position-stream equality; instances validate their influences and
 * apply their current palette with an RTZ error enclosure. No temporal
 * visibility state or cached camera decisions. */
typedef struct { double lo[3],hi[3]; } ps3_rigid_bounds;
static int ps3_rigid_bounds_source(const unsigned char* xyz,unsigned vertices,ps3_rigid_bounds* out){
    if(!vertices || vertices>4096)return 0;
    for(unsigned k=0;k<3;k++){out->lo[k]=INFINITY;out->hi[k]=-INFINITY;}
    for(unsigned v=0;v<vertices;v++)for(unsigned k=0;k<3;k++){
        uint32_t bits=ps3_geo_read_be32(xyz+v*12+k*4),magnitude=bits&0x7fffffff;
        if(magnitude>0x53800000)return 0;
        if(magnitude<0x00800000)bits=0; // Original position FMA uses DAZ.
        float f;memcpy(&f,&bits,4);double x=f;
        if(x<out->lo[k])out->lo[k]=x;if(x>out->hi[k])out->hi[k]=x;
    }
    return 1;
}
/* The reusable metadata belongs to the source mesh. Instance matrices are
 * applied to its bounds on every use; moving instances do not evict meshes. */
static int ps3_rigid_bounds_transform(const ps3_rigid_bounds* source,const unsigned char* palette,ps3_rigid_bounds* out){
    u128 w=spu_zero(),scale=spu_zero();for(unsigned k=0;k<4;k++){w._f32[k]=255;scale._u32[k]=0x3b808080;}
    w=spu_native_fp_fm(w,scale);
    for(unsigned r=0;r<3;r++){
        u128 p=ps3_skin4_load(palette+r*16);
        for(unsigned k=0;k<4;k++)if((p._u32[k]&0x7fffffff)>0x53800000)return 0;
        u128 m=spu_native_fp_fm(w,p);
        for(unsigned k=0;k<3;k++)m=spu_native_fp_fma(spu_zero(),p,m);
        double lo=m._f32[3],hi=lo,mag=fabs(lo);
        for(unsigned k=0;k<3;k++){
            double a=m._f32[k]*source->lo[k],b=m._f32[k]*source->hi[k];
            lo+=fmin(a,b);hi+=fmax(a,b);mag+=fmax(fabs(a),fabs(b));
        }
        if(!isfinite(mag)||mag>1e12)return 0;
        double err=mag*1e-6+1e-36;out->lo[r]=lo-err;out->hi[r]=hi+err;
    }
    return 1;
}
static int ps3_rigid_bounds_make(const unsigned char* xyz,const unsigned char* inf,
    const unsigned char* palette,unsigned vertices,ps3_rigid_bounds* out){
    if(!vertices || vertices>4096)return 0;
    static const unsigned char rigid[8]={255,0,0,0,0,0,0,0};
    for(unsigned v=0;v<vertices;v++)if(memcmp(inf+v*8,rigid,8))return 0;
    u128 w=spu_zero(),scale=spu_zero(),m[3],a=spu_zero(),b=spu_zero(),c=spu_zero(),t=spu_zero();
    for(unsigned k=0;k<4;k++){w._f32[k]=255;scale._u32[k]=0x3b808080;}
    w=spu_native_fp_fm(w,scale);
    for(unsigned r=0;r<3;r++){
        u128 p=ps3_skin4_load(palette+r*16);
        for(unsigned k=0;k<4;k++)if((p._u32[k]&0x7fffffff)>0x53800000)return 0;
        m[r]=spu_native_fp_fm(w,p);
        for(unsigned k=0;k<3;k++)m[r]=spu_native_fp_fma(spu_zero(),p,m[r]);
        a._u32[r]=m[r]._u32[r];b._u32[r]=m[r]._u32[(r+1)%3];
        c._u32[r]=m[r]._u32[(r+2)%3];t._u32[r]=m[r]._u32[3];
        out->lo[r]=INFINITY;out->hi[r]=-INFINITY;
    }
    a._u32[3]=0x3f800000;
    for(unsigned v=0;v<vertices;v++){
        u128 p=spu_zero(),q=spu_zero(),s=spu_zero();p._u32[3]=q._u32[3]=s._u32[3]=0x3f800000;
        for(unsigned k=0;k<3;k++){
            p._u32[k]=ps3_geo_read_be32(xyz+v*12+k*4);
            if((p._u32[k]&0x7fffffff)>0x53800000)return 0;
        }
        for(unsigned k=0;k<3;k++){q._u32[k]=p._u32[(k+1)%3];s._u32[k]=p._u32[(k+2)%3];}
        u128 posed=spu_native_fp_fma(p,a,t);
        posed=spu_native_fp_fma(q,b,posed);posed=spu_native_fp_fma(s,c,posed);
        for(unsigned k=0;k<3;k++){
            if((posed._u32[k]&0x7fffffff)>0x53800000)return 0;
            double x=posed._f32[k];if(x<out->lo[k])out->lo[k]=x;if(x>out->hi[k])out->hi[k]=x;
        }
    }
    return 1;
}
/* Conservative enclosure of the EXISTING SPU projection, including reciprocal
 * LUT/Newton and RTZ errors. Unsupported W/magnitude ranges keep the original.
 * Return a common rejecting clip plane, or zero. No backface approximation. */
static unsigned ps3_rigid_bounds_clip(const ps3_rigid_bounds* bounds,
    const ps3_geometry_projection_job* j){
    u128 transform[4],last=spu_zero();last._u32[3]=0x3f800000;
    double lo[4],hi[4];
    for(unsigned r=0;r<4;r++){
        u128 t=spu_native_fp_fm(ps3_skin4_splat(j->projection[r],0),j->world_view[0]);
        t=spu_native_fp_fma(ps3_skin4_splat(j->projection[r],1),j->world_view[1],t);
        t=spu_native_fp_fma(ps3_skin4_splat(j->projection[r],2),j->world_view[2],t);
        transform[r]=spu_native_fp_fma(ps3_skin4_splat(j->projection[r],3),last,t);
        double lower=transform[r]._f32[3],upper=lower,mag=fabs(lower);
        if(!isfinite(lower))return 0;
        for(unsigned k=0;k<3;k++){
            double a=transform[r]._f32[k]*bounds->lo[k],b=transform[r]._f32[k]*bounds->hi[k];
            if(!isfinite(a)||!isfinite(b))return 0;
            lower+=fmin(a,b);upper+=fmax(a,b);mag+=fmax(fabs(a),fabs(b));
        }
        if(mag>1e30)return 0;
        // > gamma(3) for single RTZ plus double-bound evaluation and FTZ.
        double err=mag*1e-6+1e-36;lo[r]=lower-err;hi[r]=upper+err;
    }
    if(!(lo[3]>1e-9 && hi[3]<1e9))return 0;
    unsigned mask=0;
    for(unsigned r=0;r<3;r++){
        double a=lo[r]/lo[3],b=lo[r]/hi[3],c=hi[r]/lo[3],d=hi[r]/hi[3];
        double low=fmin(fmin(a,b),fmin(c,d)),high=fmax(fmax(a,b),fmax(c,d));
        // Proven LUT + Newton relative error < 5.21e-7; allow 2e-6
        // including normalized multiply, double arithmetic and FTZ.
        double err=fmax(fabs(low),fabs(high))*2e-6+1e-36;
        low-=err;high+=err;
        double scale=j->viewport_scale._f32[r],offset=j->viewport_offset._f32[r];
        double minimum=j->minimum._f32[r],maximum=j->maximum._f32[r];
        if(!isfinite(scale)||!isfinite(offset)||!isfinite(minimum)||!isfinite(maximum))return 0;
        a=low*scale;b=high*scale;low=fmin(a,b)+offset;high=fmax(a,b)+offset;
        err=(fmax(fabs(a),fabs(b))+fabs(offset))*3e-7+1e-36;
        if(high+err<minimum)mask|=64u>>(r*2);
        if(low-err>maximum)mask|=128u>>(r*2);
    }
    return mask;
}
#endif
#endif
