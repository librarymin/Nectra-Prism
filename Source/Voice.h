#pragma once
#include "VoiceWeights.h"
// Short and long energy features are causal. The history stores only earlier
// 19 ms averages. The two heads estimate additive and late-reflection power.
template<int N> struct Voice {
    static constexpr int B=N/2+1, bands=20;
    using Band=std::array<float,B>;
    int edge[21]{},lag=1,pos=0;
    float fast[20]{},slow[20]{},delayed[500][20]{},reduction[20]{};
    float a=0,b=0,open=0,close=0;
    void prepare(double sr){
        const double dt=N/(4.*sr);
        auto coef=[&](double t){return float(-std::expm1(-dt/t));};
        a=coef(.019);b=coef(.24);open=coef(.0022);close=coef(.015);
        lag=std::clamp(int(std::round(.041/dt)),1,500);pos=0;
        for(int i=0;i<20;i++)edge[i]=std::min(B,int(std::round(vocal::edges[i]*(N/128.)*48000/sr)));
        edge[20]=B;
        std::fill_n(fast,20,0);std::fill_n(slow,20,0);std::fill_n(reduction,20,0);
        std::memset(delayed,0,sizeof(delayed));
    }
    static float ratio(float x,float y){
        return std::clamp(.25f*std::log((x+1.e-10f)/(y+1.e-10f)),-3.f,3.f);
    }
    template<int I,int O> static void layer(float* out,const float* in,const float* w,const float* bias){
        std::copy_n(bias,O,out);
        for(int i=0;i<I;i++)for(int j=0;j<O;j++)out[j]+=in[i]*w[i*O+j];
        for(int j=0;j<O;j++)out[j]=std::max(0.f,out[j]);
    }
    void infer(const Band& p,Band& result,float focus,float tail,float duration){
        using namespace vocal;
        float x[120]{},h[112],g[72],m[40],avg=0,base=0;
        for(int j=0;j<20;j++){
            float u=0;
            for(int i=edge[j];i<edge[j+1];i++)u+=p[i];
            if(edge[j+1]==edge[j]&&edge[j]<B)u=p[edge[j]];
            u/=std::max(1,edge[j+1]-edge[j]);
            avg+=u*.05f;fast[j]+=a*(u-fast[j]);slow[j]+=b*(u-slow[j]);base+=slow[j]*.05f;
            x[j]=u;
        }
        for(int j=0;j<20;j++){
            float u=x[j];
            x[j]=ratio(u,avg);x[j+20]=ratio(u,fast[j]);x[j+40]=ratio(u,slow[j]);
            x[j+60]=ratio(fast[j],delayed[pos][j]);x[j+80]=ratio(slow[j],base);x[j+100]=ratio(fast[j],slow[j]);
            delayed[pos][j]=fast[j];
        }
        pos=(pos+1)%lag;
        layer<120,112>(h,x,w0,b0);layer<112,72>(g,h,w1,b1);layer<72,40>(m,g,w2,b2);
        for(int j=0;j<20;j++){
            float noise=std::min(m[j],1.f),late=std::min(m[j+20],1.f);
            float n=std::max(0.f,(noise-.14f)/.86f);
            float r=std::max(0.f,(late-.28f)/.72f);
            float target=std::min(.96f,focus*n+tail*r*(.84f+duration*.50f));
            reduction[j]+=(target-reduction[j])*(target>reduction[j]?close:open);
        }
        for(int j=0;j<20;j++){
            for(int k=edge[j];k<edge[j+1];k++){
                float t=(k-edge[j]+.5f)/(edge[j+1]-edge[j])-.5f;
                int next=std::clamp(j+(t>0?1:-1),0,19);
                result[k]=1.f-(reduction[j]+std::abs(t)*(reduction[next]-reduction[j]));
            }
        }
    }
};
