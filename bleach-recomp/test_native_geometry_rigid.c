#include <assert.h>
#include <stdio.h>
#include "native_geometry_rigid_runtime.h"
int main(void){
    _mm_setcsr(0xffc0);
    unsigned char xyz[48]={0},inf[32]={0},pal[48]={0};
    for(unsigned i=0;i<4;i++)inf[i*8]=255;
    for(unsigned i=0;i<3;i++)ps3_geo_write_be32(pal+(i*4+i)*4,0x3f800000);
    ps3_geometry_projection_job j={0};
    for(unsigned i=0;i<3;i++){j.world_view[i]._f32[i]=1;j.projection[i]._f32[i]=1;
        j.viewport_scale._f32[i]=1;j.minimum._f32[i]=-1;j.maximum._f32[i]=1;}
    j.projection[3]._f32[3]=1;
    ps3_rigid_bounds b,again;
    assert(bleach_rigid_cached(xyz,inf,pal,4,&b));assert(!ps3_rigid_bounds_clip(&b,&j));
    assert(bleach_rigid_cached(xyz,inf,pal,4,&again));assert(!memcmp(&b,&again,sizeof(b)));
    // Same addresses with changed content must never reuse stale visibility.
    ps3_geo_write_be32(pal+12,0x41200000);assert(bleach_rigid_cached(xyz,inf,pal,4,&b));
    assert(ps3_rigid_bounds_clip(&b,&j)&128);
    ps3_geo_write_be32(pal+12,0);assert(bleach_rigid_cached(xyz,inf,pal,4,&b));assert(!ps3_rigid_bounds_clip(&b,&j));
    ps3_geo_write_be32(xyz+36,0x41200000);assert(bleach_rigid_cached(xyz,inf,pal,4,&b));assert(!ps3_rigid_bounds_clip(&b,&j));
    inf[24]=254;assert(!bleach_rigid_cached(xyz,inf,pal,4,&b));inf[24]=255;
    ps3_geo_write_be32(xyz+36,0x7fc00000);assert(!bleach_rigid_cached(xyz,inf,pal,4,&b));
    ps3_geo_write_be32(xyz+36,0);assert(bleach_rigid_cached(xyz,inf,pal,4,&b));
    j.projection[3]._f32[3]=0;j.projection[3]._f32[2]=1;assert(!ps3_rigid_bounds_clip(&b,&j));
    puts("PASS: exact cache invalidation, whole-volume clipping, padding influence and numeric fallbacks");
    return 0;
}
