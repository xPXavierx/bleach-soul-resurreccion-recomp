#ifndef BLEACH_NATIVE_GEOMETRY_RIGID_RUNTIME_H
#define BLEACH_NATIVE_GEOMETRY_RIGID_RUNTIME_H
#include "native_geometry_rigid_bounds.h"
#include "native_geometry_triangle_plan.h"
#if defined(__FMA__)
typedef struct {uint64_t hash,age;unsigned bytes,vertices;int valid;unsigned char* input;ps3_rigid_bounds bounds;} bleach_rigid_entry;
typedef struct {bleach_rigid_entry entries[256];uint64_t age;size_t bytes;} bleach_rigid_cache;
static uint64_t bleach_rigid_hash(uint64_t h,const unsigned char* p,size_t n){
    // Hash only selects candidates; full equality below authorizes reuse.
    uint64_t a=h,b=h^UINT64_C(0x9e3779b97f4a7c15);
    while(n>=16){uint64_t x,y;memcpy(&x,p,8);memcpy(&y,p+8,8);
        a=(a^x)*UINT64_C(0x9e3779b185ebca87);b=(b^y)*UINT64_C(0xc2b2ae3d27d4eb4f);p+=16;n-=16;}
    while(n--)a=(a^*p++)*UINT64_C(0x9e3779b185ebca87);
    h=a^(b+(b>>29));return h^(h>>32);
}
static int bleach_rigid_cached(const unsigned char* xyz,const unsigned char* inf,
    const unsigned char* pal,unsigned n,ps3_rigid_bounds* out){
#ifdef BLEACH_RIGID_CACHE_START
    uint64_t cache_started=BLEACH_RIGID_CACHE_START();
#endif
    // Validate the instance separately. Neither pose nor influence bytes are
    // part of the persistent source identity. Unsupported weights never pay
    // for hashing/copying a mesh or consume a cache slot.
    const __m128i rigid=_mm_set1_epi64x(255);
    for(unsigned v=0;v+1<n;v+=2){
        __m128i pair=_mm_loadu_si128((const __m128i*)(inf+v*8));
        if(_mm_movemask_epi8(_mm_cmpeq_epi8(pair,rigid))!=65535)return 0;
    }
    if(n&1){uint64_t last;memcpy(&last,inf+(n-1)*8,8);if(last!=255)return 0;}
    static SPU_THREAD_LOCAL bleach_rigid_cache* cache;
    if(!cache)cache=(bleach_rigid_cache*)calloc(1,sizeof(*cache));
    if(!cache)return 0;
    unsigned xyz_bytes=n*12,bytes=xyz_bytes;
    uint64_t h=bleach_rigid_hash(n,xyz,xyz_bytes);
    bleach_rigid_entry* victim=0;unsigned bucket=(unsigned)(h&63)*4;++cache->age;
    for(unsigned i=0;i<4;i++){
        bleach_rigid_entry* e=&cache->entries[bucket+i];
        if(e->input && e->hash==h && e->vertices==n && !memcmp(e->input,xyz,xyz_bytes)){
            e->age=cache->age;
            int valid=e->valid && ps3_rigid_bounds_transform(&e->bounds,pal,out);
#ifdef BLEACH_RIGID_CACHE_END
            BLEACH_RIGID_CACHE_END(cache_started,1,valid);
#endif
            return valid;
        }
        if(!victim || e->age<victim->age)victim=e;
    }
    ps3_rigid_bounds bounds={{0},{0}};
    int source_valid=ps3_rigid_bounds_source(xyz,n,&bounds);
    if(cache->bytes-victim->bytes+bytes<=4*1024*1024){
        unsigned char* copy=(unsigned char*)malloc(bytes);
        if(copy){memcpy(copy,xyz,xyz_bytes);
            cache->bytes=cache->bytes-victim->bytes+bytes;free(victim->input);
            *victim=(bleach_rigid_entry){h,cache->age,bytes,n,source_valid,copy,bounds};}
    }
    int valid=source_valid && ps3_rigid_bounds_transform(&bounds,pal,out);
#ifdef BLEACH_RIGID_CACHE_END
    BLEACH_RIGID_CACHE_END(cache_started,0,valid);
#endif
    return valid;
}
static int bleach_rigid_enabled(void){
#ifdef BLEACH_RIGID_TRIAL_ENABLED
    return BLEACH_RIGID_TRIAL_ENABLED();
#else
    static SPU_THREAD_LOCAL int mode=-1;
    if(mode<0){const char* e=getenv("BLEACH_NATIVE_RIGID_CULL");mode=e&&!strcmp(e,"1");}
    return mode;
#endif
}
static void bleach_rigid_view(const unsigned char* d,ps3_geometry_projection_job* j){
    memset(j,0,sizeof(*j));
    for(unsigned k=0;k<3;k++)j->world_view[k]=ps3_skin4_load(d+0xa0+k*16);
    for(unsigned k=0;k<4;k++)j->projection[k]=ps3_skin4_load(d+0xe0+k*16);
    j->viewport_scale=ps3_skin4_load(d+0x120);j->viewport_offset=ps3_skin4_load(d+0x130);
    unsigned x=bleach_triangle_be16(d+0xd0),y=bleach_triangle_be16(d+0xd2);
    j->minimum._f32[0]=(float)x;j->minimum._f32[1]=(float)y;
    j->maximum._f32[0]=(float)((x+bleach_triangle_be16(d+0xd4))&65535);
    j->maximum._f32[1]=(float)((y+bleach_triangle_be16(d+0xd6))&65535);
    u128 z0=spu_zero(),z1=spu_zero();z0._u32[0]=ps3_geo_read_be32(d+0xd8);z1._u32[0]=ps3_geo_read_be32(d+0xdc);
    int swap=spu_fcgt(z0,z1)._u32[0]!=0;j->minimum._u32[2]=swap?z1._u32[0]:z0._u32[0];j->maximum._u32[2]=swap?z0._u32[0]:z1._u32[0];
}
#endif
#endif
