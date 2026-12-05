#ifndef BLEACH_NATIVE_GEOMETRY_PACK_PLAN_H
#define BLEACH_NATIVE_GEOMETRY_PACK_PLAN_H
#include "native_geometry_decode_plan.h"
#include "native_geometry_pack.h"
#if defined(__FMA__)
typedef struct bleach_pack_plan {
    ps3_geometry_pack_job job;
    uint32_t descriptor,destination,first_free;
} bleach_pack_plan;
static int bleach_pack_prepare(unsigned char* ls,size_t capacity,uint32_t descriptor,
    uint32_t stack,bleach_pack_plan* p) {
    static const unsigned char format[24]={2,16,2,0,0,0,0,0,0,2,3,1,12,0,0,0,12,6,1,2,4,2,0,0};
    if((descriptor&15) || stack<1280 || stack>capacity-32 ||
       !bleach_decode_range(descriptor,416,capacity) ||
       ps3_geo_overlap(ls+descriptor,416,ls+stack-1280,1312))return 0;
    const unsigned char* d=ls+descriptor;
    const unsigned count=(unsigned)d[8]*256+d[9],rounded=(count+3)&~3u;
    if((d[0]&16) || !count || count>4096)return 0;
    memset(p,0,sizeof(*p));p->descriptor=descriptor;p->job.vertices=rounded;
    if(d[4]==0)p->job.stride=12;
    else if(d[4]==255) {
        const uint32_t at=ps3_geo_read_be32(d+0x74);
        if(!bleach_decode_range(at,sizeof(format),capacity) || memcmp(ls+at,format,sizeof(format)) ||
           ps3_geo_read_be32(d+0x84))return 0;
        p->job.stride=16;
        if(!bleach_decode_range(0xac50,32,capacity))return 0;
        p->job.normal_scale=ps3_skin4_load(ls+0xac50);p->job.normal_bias=ps3_skin4_load(ls+0xac60);
    }else return 0;
    const uint32_t addresses[3]={ps3_geo_read_be32(d+0x5c),ps3_geo_read_be32(d+0x60),ps3_geo_read_be32(d+0x58)};
    if(p->job.stride==16)for(unsigned tag=1;tag<=2;tag++) {
        unsigned found=0;
        for(unsigned slot=0;slot<16;slot++)if(d[0x160+slot]==tag) {
            if(ps3_geo_read_be32(d+0x10+slot*4)!=addresses[tag-1])return 0;
            ++found;
        }
        if(found!=1)return 0;
    }
    const size_t sizes[3]={(size_t)rounded*16,p->job.stride==16?(size_t)rounded*16:0,(size_t)rounded*p->job.stride};
    for(unsigned k=0;k<3;k++)if(sizes[k]) {
        if(!addresses[k] || (addresses[k]&15) || !bleach_decode_range(addresses[k],sizes[k],capacity) ||
           ps3_geo_overlap(ls+addresses[k],sizes[k],ls+descriptor,416) ||
           ps3_geo_overlap(ls+addresses[k],sizes[k],ls+stack-1280,1312))return 0;
    }
    if(p->job.stride==16 && ps3_geo_overlap(ls+addresses[2],sizes[2],
       ls+ps3_geo_read_be32(d+0x74),sizeof(format)))return 0;
    p->job.positions=(ps3_geometry_input){ls+addresses[0],sizes[0]};
    p->job.normals=(ps3_geometry_input){sizes[1]?ls+addresses[1]:NULL,sizes[1]};
    p->job.packed=(ps3_geometry_output){ls+addresses[2],sizes[2]};p->destination=addresses[2];
    p->first_free=p->destination+((count*p->job.stride+15)&~15u);
    return ps3_geometry_pack_valid(&p->job);
}
static void bleach_pack_execute(unsigned char* ls,const bleach_pack_plan* p) {
    ps3_geometry_pack_unchecked(&p->job);
    ps3_geo_write_be32(ls+p->descriptor+0x54,p->destination);
    ps3_geo_write_be32(ls+p->descriptor+0x58,p->first_free);
}
#endif
#endif
