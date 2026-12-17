// Compare to 0.20 operations on real input and independent complex spectra.
#include "PrismFFT.h"
#include <array>
#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
template<int N> void verify(){
    using C=std::complex<float>;
    std::array<C,N> ref{},test{};
    C roots[N/2];int rev[N]{};
    for(int i=0;i<N/2;i++)roots[i]=std::polar(1.f,-6.28318530718f*i/N);
    for(int i=0;i<N;i++)for(int j=1;j<N;j*=2)rev[i]=2*rev[i]+!!(i&j);
    PrismFFT<N> plan;plan.prepare();
    std::mt19937 rng(333+N);std::uniform_real_distribution<float> rand(-16,16);
    float maxError=0;
    for(int t=0;t<128;t++){
        bool inv=t%2;
        for(int i=0;i<N;i++){
            ref[i]=t<2?C(i==0?1.f:0.f,0.f):C(rand(rng),inv?rand(rng):0.f);
            test[inv?i:rev[i]]=ref[i];
        }
        if(inv)plan.template transform<true>(test.data(),rev);
        else plan.template transform<false>(test.data(),rev);
        for(int i=0;i<N;i++)if(i<rev[i])std::swap(ref[i],ref[rev[i]]);
        for(int n=2,stride=N/2;n<=N;n*=2,stride/=2)for(int j=0;j<N;j+=n)for(int k=0;k<n/2;k++){
            C r=roots[k*stride];C v=ref[j+k+n/2]*(inv?std::conj(r):r);
            ref[j+k+n/2]=ref[j+k]-v;ref[j+k]+=v;
        }
        for(int j=0;j<N;j++){
            float err=std::abs(ref[j]-test[j]);
            if(!std::isfinite(err)||err!=0)throw std::runtime_error("FFT regression");
            maxError=std::max(maxError,err);
        }
    }
    std::cout<<N<<" bins, 64 forward + 64 inverse trials, max error "<<maxError<<" PASS\n";
}
int main(){verify<128>();verify<512>();verify<1024>();verify<4096>();}
