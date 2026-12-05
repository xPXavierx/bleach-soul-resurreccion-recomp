#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "native_geometry_pack_plan.h"
typedef struct snapshot { uint32_t regs[128][4]; unsigned char ls[0x40000]; } snapshot;
typedef struct record {
    uint32_t index,target,ret,image,mxcsr,status0,status1,reserved;
    uint64_t key,padding;snapshot before,after;
} record;
_Static_assert(sizeof(record)==528432,"capture record ABI");

int main(int argc,char** argv){
 if(argc!=2){fprintf(stderr,"usage: test_native_geometry_pack capture.bin\n");return 2;}
 FILE* f=fopen(argv[1],"rb");unsigned char head[16];unsigned n,bytes;
 if(!f || fread(head,16,1,f)!=1 || memcmp(head,"GEOCTR1",8))return 3;
 memcpy(&n,head+12,4);memcpy(&bytes,head+8,4);if(bytes!=sizeof(record))return 4;
 record* r=malloc(sizeof(*r));unsigned char* a=malloc(0x40000);unsigned pass=0,skip=0;
 for(unsigned i=0;i<n;i++){
  if(fread(r,sizeof(*r),1,f)!=1)return 5;if(r->target!=0x4190)continue;
  memcpy(a,r->before.ls,0x40000);_mm_setcsr(r->mxcsr);bleach_pack_plan p;
  unsigned d=r->before.regs[3][0],sp=r->before.regs[1][0];
  if(!bleach_pack_prepare(a,0x40000,d,sp,&p)){printf("DECLINED %u format=%u\n",i,a[d+4]);skip++;continue;}
  bleach_pack_execute(a,&p);unsigned diff=0;
  for(unsigned j=0;j<0x40000;j++)if(!(j>=sp-1280&&j<sp+32)&&a[j]!=r->after.ls[j]){
   if(diff++<4)printf("DIFF %u at=%x native=%02x ref=%02x\n",i,j,a[j],r->after.ls[j]);
  }
  if(diff){printf("FAIL count=%u stride=%u diff=%u\n",p.job.vertices,p.job.stride,diff);return 1;}
  if(p.destination!=r->after.regs[3][0]){puts("return mismatch");return 2;}pass++;
  // Unsupported formats, incomplete spans, and source/output aliasing must
  // decline before any write; retain the original routine for these jobs.
  unsigned char saved=a[d+4];a[d+4]=5;
  if(bleach_pack_prepare(a,0x40000,d,sp,&p))return 6;a[d+4]=saved;
  if(bleach_pack_prepare(a,d+415,d,sp,&p))return 7;
  uint32_t free_at=ps3_geo_read_be32(a+d+0x58);
  ps3_geo_write_be32(a+d+0x58,ps3_geo_read_be32(a+d+0x5c));
  if(bleach_pack_prepare(a,0x40000,d,sp,&p))return 8;
  ps3_geo_write_be32(a+d+0x58,free_at);
 }
 printf("PASS=%u DECLINED=%u full non-stack LS and return value\n",pass,skip);fclose(f);free(r);free(a);return !pass || skip;
}
