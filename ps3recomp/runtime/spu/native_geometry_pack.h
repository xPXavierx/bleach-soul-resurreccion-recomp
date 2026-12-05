#ifndef PS3_NATIVE_GEOMETRY_PACK_H
#define PS3_NATIVE_GEOMETRY_PACK_H
#include "native_geometry_decode.h"
#include "spu_skinning_cyclic4.h"
#if defined(__FMA__)
/* Typed final streams: one traversal writes complete vertices, instead of
 * rebuilding interleaved quadwords separately for each attribute. Input and
 * output are caller-owned; no context, allocation or publication is hidden. */
typedef struct ps3_geometry_pack_job {
    ps3_geometry_input positions,normals;
    ps3_geometry_output packed;
    unsigned vertices,stride;
    u128 normal_scale,normal_bias;
} ps3_geometry_pack_job;
static int ps3_geometry_pack_valid(const ps3_geometry_pack_job* j) {
    if(!j || !j->vertices || j->vertices>4096 || (j->vertices&3) ||
       (j->stride!=12 && j->stride!=16) || !j->positions.data || !j->packed.data ||
       j->positions.bytes<(size_t)j->vertices*16 || j->packed.bytes<(size_t)j->vertices*j->stride ||
       ps3_geo_overlap(j->positions.data,j->positions.bytes,j->packed.data,j->packed.bytes))return 0;
    return j->stride==12 || (j->normals.data && j->normals.bytes>=(size_t)j->vertices*16 &&
       !ps3_geo_overlap(j->normals.data,j->normals.bytes,j->packed.data,j->packed.bytes));
}
static void ps3_geometry_pack_unchecked(const ps3_geometry_pack_job* j) {
    if(j->stride==12) {
        for(unsigned i=0;i<j->vertices;i++)memcpy(j->packed.data+i*12,j->positions.data+i*16,12);
    }else{
        for(unsigned i=0;i<j->vertices;i++) {
            const u128 n=ps3_skin4_load(j->normals.data+i*16);
            const u128 q=spu_cflts(spu_native_fp_fma(n,j->normal_scale,j->normal_bias),142);
            const uint32_t word=((q._u32[0]>>21)&2047) | (((q._u32[1]>>21)&2047)<<11) |
                ((q._u32[2]>>22)<<22);
            memcpy(j->packed.data+i*16,j->positions.data+i*16,12);
            ps3_geo_write_be32(j->packed.data+i*16+12,word);
        }
    }
}
#endif
#endif
