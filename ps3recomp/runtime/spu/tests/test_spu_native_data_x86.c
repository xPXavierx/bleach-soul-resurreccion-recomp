#include "spu_native_data_x86.h"
#include <stdio.h>
#include <stdlib.h>
static unsigned checked;
static uint32_t state=0x71682345u;
static uint32_t next(void) {state^=state<<13;state^=state>>17;state^=state<<5;return state;}
static void equal(u128 a,u128 b,const char* op) {
    ++checked;
    if(memcmp(&a,&b,sizeof a)) {fprintf(stderr,"FAIL %s case %u\n",op,checked);abort();}
}
static void check(u128 a,u128 b) {
    equal(spu_native_data_cntb(a),spu_cntb_ref(a),"cntb");
    equal(spu_native_data_rotqmby(a,b),spu_rotqmby_ref(a,b),"rotqmby");
    equal(spu_native_data_rotqmbybi(a,b),spu_rotqmbybi_ref(a,b),"rotqmbybi");
    equal(spu_native_data_rotqmbyi(a,(int)b._u32[0]),spu_rotqmbyi_ref(a,(int)b._u32[0]),"rotqmbyi");
    equal(spu_native_data_gb(a),spu_gb_ref(a),"gb");
    equal(spu_native_data_gbh(a),spu_gbh_ref(a),"gbh");
    equal(spu_native_data_gbb(a),spu_gbb_ref(a),"gbb");
    equal(spu_native_data_frest(a),spu_frest(a),"frest");
}
int main(void) {
    u128 a,b=spu_zero();
    for(unsigned v=0;v<256;v++) {
        memset(&a,v,sizeof a);
        for(unsigned shift=0;shift<256;shift++) {b._u32[0]=shift;check(a,b);}
    }
    for(unsigned bit=0;bit<128;bit++) {
        a=spu_zero();a._u32[bit/32]=1u<<(bit%32);check(a,b);
    }
    /* All reciprocal LUT/exponent/sign combinations and discarded mantissa bits. */
    for(unsigned e=0;e<256;e++)for(unsigned f=0;f<32;f++)for(unsigned sign=0;sign<2;sign++) {
        for(unsigned lane=0;lane<4;lane++)a._u32[lane]=(sign<<31)|(e<<23)|(f<<18)|((lane&1)?0x3ffffu:0);
        equal(spu_native_data_frest(a),spu_frest(a),"frest exhaustive");
    }
    for(unsigned i=0;i<100000;i++) {
        for(unsigned j=0;j<4;j++) {a._u32[j]=next();b._u32[j]=next();}
        check(a,b);
    }
    printf("PASS native SPU data: %u exact vector comparisons\n",checked);
    return 0;
}
