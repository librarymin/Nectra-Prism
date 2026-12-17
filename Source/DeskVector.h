#pragma once
// Selected during prepare, never from the audio callback. No FMA or horizontal
// reductions: every output sees exactly the original multiply / add order.
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(PRISM_PORTABLE)
#include <cpuid.h>
#include <immintrin.h>
#define PRISM_DESK_AVX
namespace prism_cpu {
inline bool wide(){
    unsigned a,b,c,d;
    if(!__get_cpuid(1,&a,&b,&c,&d)||(c&bit_AVX)==0||(c&bit_OSXSAVE)==0)return false;
    unsigned lo,hi;
    __asm__ volatile("xgetbv":"=a"(lo),"=d"(hi):"c"(0));
    return (lo&6)==6;
}
template<int I,int O>
__attribute__((target("avx"),noinline)) inline void layer(float* y,const float* x,const float* w,const float* b){
    static_assert(O%8==0 && O<=80);
    __m256 sums[O/8];
    for(int j=0;j<O/8;j++)sums[j]=_mm256_loadu_ps(b+8*j);
    for(int i=0;i<I;i++){
        auto a=_mm256_broadcast_ss(x+i);
        for(int j=0;j<O/8;j++)sums[j]=_mm256_add_ps(sums[j],_mm256_mul_ps(a,_mm256_loadu_ps(w+i*O+8*j)));
    }
    for(int j=0;j<O/8;j++)_mm256_storeu_ps(y+8*j,_mm256_max_ps(_mm256_setzero_ps(),sums[j]));
}
}
#else
namespace prism_cpu {inline bool wide(){return false;}}
#endif
