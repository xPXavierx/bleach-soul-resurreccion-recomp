/* Exact AVX2 data operations for promoted SPU kernels. The caller owns CPU
 * feature dispatch. Keep scalar instruction helpers as the reference. */
#ifndef PS3_SPU_NATIVE_DATA_X86_H
#define PS3_SPU_NATIVE_DATA_X86_H
#include "spu_helpers.h"
#include <immintrin.h>

static inline u128 spu_native_data_cntb(u128 a)
{
    const __m128i table = _mm_setr_epi8(0,1,1,2,1,2,2,3,1,2,2,3,2,3,3,4);
    const __m128i mask = _mm_set1_epi8(15), x = spu__x8_ld(a);
    return spu__x8_st(_mm_add_epi8(_mm_shuffle_epi8(table,_mm_and_si128(x,mask)),
        _mm_shuffle_epi8(table,_mm_and_si128(_mm_srli_epi16(x,4),mask))));
}

static inline u128 spu_native_data_shift_bytes(u128 a, unsigned shift)
{
    /* SPU byte i occupies host byte i^3. Negative selectors and selectors
     * >=16 must become zero, not wrap as PSHUFB's low nibble normally does. */
    const __m128i positions = _mm_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12);
    const __m128i source = _mm_sub_epi8(positions,_mm_set1_epi8((char)(shift&31u)));
    return spu__x8_st(_mm_shuffle_epi8(spu__x8_ld(a),
        _mm_xor_si128(source,_mm_set1_epi8(3))));
}
static inline u128 spu_native_data_rotqmby(u128 a,u128 b)
{ return spu_native_data_shift_bytes(a,0u-b._u32[0]); }
static inline u128 spu_native_data_rotqmbybi(u128 a,u128 b)
{ return spu_native_data_shift_bytes(a,0u-(b._u32[0]>>3)); }
static inline u128 spu_native_data_rotqmbyi(u128 a,int i)
{ return spu_native_data_shift_bytes(a,0u-(unsigned)i); }

static inline u128 spu_native_data_gb(u128 a)
{
    const __m128i reversed = _mm_shuffle_epi32(spu__x8_ld(a),_MM_SHUFFLE(0,1,2,3));
    return spu__x8_st(_mm_cvtsi32_si128(_mm_movemask_ps(
        _mm_castsi128_ps(_mm_slli_epi32(reversed,31)))));
}
static inline u128 spu_native_data_gbh(u128 a)
{
    const __m128i selectors = _mm_setr_epi8(12,14,8,10,4,6,0,2,
        (char)0x80,(char)0x80,(char)0x80,(char)0x80,(char)0x80,(char)0x80,(char)0x80,(char)0x80);
    const __m128i bytes = _mm_shuffle_epi8(spu__x8_ld(a),selectors);
    return spu__x8_st(_mm_cvtsi32_si128(_mm_movemask_epi8(_mm_slli_epi16(bytes,7))&255));
}
static inline u128 spu_native_data_gbb(u128 a)
{
    const __m128i selectors = _mm_setr_epi8(12,13,14,15,8,9,10,11,4,5,6,7,0,1,2,3);
    const __m128i bytes = _mm_shuffle_epi8(spu__x8_ld(a),selectors);
    return spu__x8_st(_mm_cvtsi32_si128(_mm_movemask_epi8(_mm_slli_epi16(bytes,7))));
}

static inline u128 spu_native_data_frest(u128 a)
{
    /* Integer LUT semantics, including exponent 0 and extended exponents.
     * This is not an IEEE reciprocal approximation. */
    const __m128i x=spu__x8_ld(a), zero=_mm_setzero_si128();
    const __m128i exponent=_mm_and_si128(_mm_srli_epi32(x,23),_mm_set1_epi32(255));
    __m128i out_exp=_mm_max_epi32(_mm_sub_epi32(_mm_set1_epi32(253),exponent),zero);
    out_exp=_mm_blendv_epi8(out_exp,_mm_set1_epi32(255),_mm_cmpeq_epi32(exponent,zero));
    const __m128i index=_mm_and_si128(_mm_srli_epi32(x,18),_mm_set1_epi32(31));
    const __m128i fraction=_mm_and_si128(_mm_i32gather_epi32((const int*)spu_frest_fraction_lut,index,4),
        _mm_set1_epi32(0x7fffff));
    return spu__x8_st(_mm_or_si128(_mm_or_si128(fraction,_mm_slli_epi32(out_exp,23)),
        _mm_and_si128(x,_mm_set1_epi32((int)0x80000000u))));
}
#endif
