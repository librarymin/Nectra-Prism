#pragma once
#include <array>
#include <algorithm>
#include <cmath>

// Bounded minimum-statistics estimate. The stored calibration never changes.
// A trimmed mean over adjacent 100 ms intervals ignores brief speech bursts.
template<int B> struct Tracker {
    using Band=std::array<float,B>;
    Band estimate{},sum{};
    std::array<Band,10> history{};
    int frames=0, period=150, pos=0, used=0;
    void restart(const Band& learned){
        estimate=learned;frames=pos=used=0;sum.fill(0);
    }
    void update(const Band& power,const Band& learned,int style){
        for(int i=0;i<B;i++)sum[i]+=power[i];
        if(++frames<period)return;
        for(int i=0;i<B;i++)history[pos][i]=sum[i]/frames;
        pos=(pos+1)%10; used=std::min(10,used+1);frames=0;sum.fill(0);
        if(used<5)return;
        // Require agreement across time and cap changes relative to the saved profile.
        int rising=0;
        Band candidate{};
        for(int i=0;i<B;i++){
            float first=1e30f, second=first;
            for(int t=0;t<used;t++){
                const float v=history[t][i]; second=std::min(second,std::max(first,v));first=std::min(first,v);
            }
            candidate[i]=second*1.10f;
            rising+=int(candidate[i]>learned[i]*1.7f);
        }
        for(int i=0;i<B;i++){
            float ceiling=style==0?(rising>B/3?25.f:5.f):2.f;
            float target=std::clamp(candidate[i],learned[i]*.15f,learned[i]*ceiling);
            if(candidate[i]>1e-17f)
                estimate[i]+=(target-estimate[i])*(target<estimate[i]?.42f:.25f);
        }
    }
};
