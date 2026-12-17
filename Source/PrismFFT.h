#pragma once
#include <complex>
#include <algorithm>
#if defined(__SSE2__) && !defined(PRISM_PORTABLE)
#include <emmintrin.h>
#endif

// Radix-2 stages for the streaming audio engines. The input window is written
// in bit-reversed order. Inverse transforms receive natural-order spectra.
// Caller supplies the existing analysis/synthesis scaling.
template<int N> struct PrismFFT {
    static_assert(N>=4 && (N&(N-1))==0);
    using C=std::complex<float>;
    C factors[N]{};
    void prepare(){
        C roots[N/2];
        for(int k=0;k<N/2;k++)roots[k]=std::polar(1.f,-6.28318530718f*k/N);
        for(int h=1;h<N;h*=2)
            for(int k=0;k<h;k++)factors[h+k]=roots[k*(N/(2*h))];
    }
    template<bool inverse> void transform(C* x,const int* rev) const {
        if constexpr(inverse){
            for(int i=0;i<N;i++)if(i<rev[i])std::swap(x[i],x[rev[i]]);
        }
        for(int i=0;i<N;i+=2){
            const C a=x[i],b=x[i+1];
            x[i]=a+b;x[i+1]=a-b;
        }
        for(int h=2;h<N;h*=2)for(int j=0;j<N;j+=2*h){
#if defined(__SSE2__) && !defined(PRISM_PORTABLE)
            // Two independent complex pairs per register. No FMA, no changes
            // to the summation order. Toggle the imaginary sign for inverse.
            const __m128 sign=inverse?_mm_setr_ps(0.f,-0.f,0.f,-0.f):_mm_setr_ps(-0.f,0.f,-0.f,0.f);
            for(int k=0;k<h;k+=2){
                float* a=reinterpret_cast<float*>(x+j+k);
                float* b=reinterpret_cast<float*>(x+j+h+k);
                const __m128 w=_mm_loadu_ps(reinterpret_cast<const float*>(factors+h+k));
                const __m128 z=_mm_loadu_ps(b),u=_mm_loadu_ps(a);
                const __m128 wr=_mm_shuffle_ps(w,w,_MM_SHUFFLE(2,2,0,0));
                const __m128 wi=_mm_shuffle_ps(w,w,_MM_SHUFFLE(3,3,1,1));
                const __m128 cross=_mm_mul_ps(_mm_shuffle_ps(z,z,_MM_SHUFFLE(2,3,0,1)),wi);
                const __m128 v=_mm_add_ps(_mm_mul_ps(z,wr),_mm_xor_ps(cross,sign));
                _mm_storeu_ps(a,_mm_add_ps(u,v));_mm_storeu_ps(b,_mm_sub_ps(u,v));
            }
#else
            for(int k=0;k<h;k++){
                const C r=factors[h+k],u=x[j+k],v=x[j+h+k]*(inverse?std::conj(r):r);
                x[j+k]=u+v;x[j+h+k]=u-v;
            }
#endif
        }
    }
};
