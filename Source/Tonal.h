#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <complex>

// Select only phase-coherent mains partials. A 100 ms block contains an integer
// number of cycles at 50 and 60 Hz. Keep every common multiple only once.
class Tonal {
    using Z=std::complex<double>;
    struct Line {
        Z root{},osc{1,0},sum{},previous{},current{},goal{};
        int stable=0, missed=0;
        bool active=false;
    };
    std::array<Line,34> lines{};
    int n=0,t=0,period=4800;
    double energy=0,env=0,leak=0,mix=0,alpha=0;
    bool enabled=false;
    void finish(){
        const double power=energy/period;
        for(int i=0;i<n;i++){
            auto& l=lines[i];
            const Z v=l.sum*(2./period);
            const double mag=std::norm(v);
            // Reject isolated hits, changing pitch and broadband leakage.
            const bool stable=mag>std::max(1.e-13,.022*power) &&
                              std::norm(v-l.previous)<.028*mag;
            l.stable=stable?std::min(5,l.stable+1):0;
            if(l.stable>=3){
                l.active=true; l.missed=0;
                l.goal=.94*(v+l.previous)*.5;
            }else if(l.active){
                // Do not track speech. Drop the estimate promptly on mute/phase changes.
                if(++l.missed>10 || power<.28*std::norm(l.goal) ||
                   (power<3*std::norm(l.goal) && std::norm(v-l.goal)>.38*std::norm(l.goal))){
                    l.goal={};l.active=false;
                }
            }
            l.sum={};l.previous=v;
            if(std::abs(l.current)<1e-11 && !l.active)l.current={};
            l.osc/=std::max(1e-10,std::abs(l.osc));
        }
        t=0;energy=0;
    }
public:
    void prepare(double sr){
        n=0;period=std::max(1,int(std::round(.1*sr)));
        for(int f:{50,60})for(int k=1;k<=17;k++){
            if(f==60 && k%5==0 && k*60<=850)continue;
            if(f*k>.45*sr)continue;
            lines[n++].root=std::polar(1.,6.283185307179586*f*k/sr);
        }
        alpha=1-std::exp(-1/(sr*.012));leak=std::exp(-1/(.001*sr));
        reset();
    }
    void reset(){
        for(auto& l:lines){Z r=l.root;l={};l.root=r;}
        t=0;energy=env=mix=0;enabled=false;
    }
    int count() const {
        int c=0;for(int i=0;i<n;++i)c+=int(lines[i].active);return c;
    }
    float tick(float x,bool on){
        if(!on&&!enabled)return x;
        enabled=true;
        mix+=((on?1.:0.)-mix)*alpha;
        if(!on && mix<1e-5){reset();return x;}
        env=std::max(std::abs(double(x)),env*leak);
        energy+=double(x)*x;
        double removed=0;
        for(int i=0;i<n;i++){
            auto& l=lines[i];
            l.sum+=double(x)*std::conj(l.osc);
            l.current+=alpha*(l.goal-l.current);
            removed+=(l.osc*l.current).real();
            l.osc*=l.root;
        }
        if(++t>=period)finish();
        return float(x-mix*std::clamp(removed,-env,env));
    }
};
