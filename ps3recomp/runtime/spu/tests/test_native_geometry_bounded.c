#include <stdio.h>
#include <stdlib.h>
#include "native_geometry_triangles.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line%d case%u: %s\n",__LINE__,test,#x);return 1;}}while(0)
static uint32_t state=0x567a89;
static uint32_t random32(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
int main(void) {
    unsigned char positions[64*16],projected[2][64*16],indices[2][512];
    unsigned proofs=0,fallbacks=0;
    _mm_setcsr((_mm_getcsr()&~0x6000)|0xffc0);
    for(unsigned test=0;test<12000;test++) {
        ps3_geometry_triangles_job j={0};
        j.projection.vertices=4*(1+random32()%16);
        j.index_count=3*(1+random32()%80);j.cull=test%3;j.quantization_scale=1+(test/3)%2;
        j.projection.positions=(ps3_geometry_input){positions,j.projection.vertices*16};
        j.projection.projected=(ps3_geometry_output){projected[0],sizeof projected[0]};
        j.indices=(ps3_geometry_output){indices[0],sizeof indices[0]};
        for(unsigned k=0;k<3;k++)j.projection.world_view[k]._f32[k]=1;
        for(unsigned k=0;k<4;k++)j.projection.projection[k]._f32[k]=1;
        for(unsigned k=0;k<3;k++) {
            j.projection.viewport_scale._f32[k]=256;j.projection.viewport_offset._f32[k]=256;
            j.projection.minimum._f32[k]=-1024;j.projection.maximum._f32[k]=1024;
        }
        for(unsigned k=0;k<j.projection.vertices;k++) {
            u128 p=spu_zero();
            for(unsigned a=0;a<3;a++)p._f32[a]=(int)(random32()%8192)-4096;
            ps3_skin4_store(positions+k*16,p);
        }
        /* Normal scene data, general IEEE/SPU exponents, exact thresholds,
         * signed/subnormal zeros, cancellation and deferred partial fallback. */
        if(test%3==1) {
            unsigned k=random32()%j.projection.vertices,a=random32()%3;
            ps3_geo_write_be32(positions+k*16+a*4,random32());
        }
        if(test%3==2) {
            static const uint32_t edge[]={0,0x80000000,1,0x80000001,0x007fffff,
                0x00800000,0x49800000,0x49800001,0xc9800000,0x53800000,
                0x53800001,0x5d800000,0x5d800001,0x7f7fffff,0x7f800000,0xffffffff};
            const uint32_t v=edge[(test/3)%(sizeof edge/sizeof edge[0])];
            unsigned slot=(test/48)%5;
            if(slot==0)ps3_geo_write_be32(positions+(j.projection.vertices-1)*16,v);
            if(slot==1)j.projection.world_view[0]._u32[3]=v;
            if(slot==2)j.projection.projection[3]._u32[3]=v;
            if(slot==3)j.projection.viewport_scale._u32[0]=v;
            if(slot==4)j.projection.viewport_offset._u32[1]=v;
        }
        if(test%5==0) {
            j.projection.world_view[1]._f32[0]=-.5f;
            j.projection.projection[3]._f32[0]=1.0f;
            j.projection.projection[3]._f32[3]=0;
        }
        memset(indices,0xa5,sizeof indices);
        for(unsigned k=0;k<j.index_count;k++) {
            unsigned ix=random32()%j.projection.vertices;
            indices[0][k*2]=ix>>8;indices[0][k*2+1]=ix;
        }
        memcpy(indices[1],indices[0],sizeof indices[0]);memset(projected,0xa5,sizeof projected);
        CHECK(ps3_geometry_triangles_valid(&j));
        ps3_geometry_triangles_result ref,fast;
        ps3_geometry_triangles_unchecked(&j,&ref);
        j.indices.data=indices[1];j.projection.projected.data=projected[1];
        if(ps3_geometry_project_bounded_try(&j.projection))proofs++;else fallbacks++;
        memset(projected[1],0xa5,sizeof projected[1]);
        ps3_geometry_triangles_bounded_unchecked(&j,&fast);
        CHECK(!memcmp(&ref,&fast,sizeof ref));
        CHECK(!memcmp(projected[0],projected[1],sizeof projected[0]));
        CHECK(!memcmp(indices[0],indices[1],sizeof indices[0]));
    }
    printf("PASS 12000 exact full-output cases; projection proofs=%u fallbacks=%u\n",proofs,fallbacks);
    return !proofs || !fallbacks;
}
