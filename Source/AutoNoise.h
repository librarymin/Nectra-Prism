#pragma once
#include <array>
#include <algorithm>
#include <cmath>

// Temporary noise floor, independent of saved/manual calibration. Only admit
// quiet, stationary, broadband intervals; never use a single quiet frame.
// All memory is fixed and evaluation is bounded by B, with no added lookahead.
template<int B,int N> struct AutoNoise {
    using Band=std::array<float,B>;
    Band floor{},sum{},previous{},candidate{};
    int frames=0,accepted=0;
    bool valid=false;
    void reset(){*this={};}
    void update(const Band& p,int period){
        for(int k=0;k<B;k++)sum[k]+=p[k];
        if(++frames<period)return;
        Band current{};
        float total=0,peak=0,second=0,third=0,prevTotal=0;
        for(int k=0;k<B;k++){
            current[k]=sum[k]/frames;total+=current[k];float v=current[k];if(v>peak){third=second;second=peak;peak=v;}else if(v>second){third=second;second=v;}else third=std::max(third,v);prevTotal+=previous[k];
        }
        frames=0;sum.fill(0);
        const float power=total*(16.f/(3.f*N*N));
        // -84 to -40 dBFS approximate RMS; exclude digital silence and speech
        // at ordinary recording levels. Reject strongly concentrated tones.
        bool quiet=power>=4e-9f&&power<=1e-4f&&peak<.48f*total&&(peak+second+third)<.80f*total;
        float distance=0;
        if(quiet&&accepted){
            for(int k=0;k<B;k++)distance+=std::abs(current[k]/total-previous[k]/prevTotal);
            if(total>2.f*prevTotal||prevTotal>2.f*total||distance>.48f)accepted=0;
        }
        if(!quiet){accepted=0;return;}
        previous=current;
        if(!accepted)candidate=current;
        else for(int k=0;k<B;k++)candidate[k]+=(current[k]-candidate[k])/float(accepted+1);
        if(++accepted<6)return;
        for(int k=0;k<B;k++){
            const float target=.78f*candidate[k];
            floor[k]=valid?floor[k]+(target-floor[k])*(target<floor[k]?.5f:.28f):target;
        }
        valid=true;accepted=0;
    }
};
