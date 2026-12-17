#pragma once
#include "MaskWeights.h"
template<int Size> struct SpeechMask {
    static constexpr int Bins=Size/2+1;using Band=std::array<float,Bins>;
    float update=0,rise=0,fall=0;
    static constexpr int count=mask_weights::B;
    float memory[count]{},gain[count]{};
    int edges[count+1]{};
    void prepare(double sr){
        for(int i=0;i<=count;i++)edges[i]=std::min(Bins,int(std::round(mask_weights::edge[i]*(Size/2048.)*48000./sr)));
        edges[count]=Bins;
        double ratio=Size/2048.*48000./sr;
        update=float(1-std::pow(.93,ratio));rise=float(1-std::pow(.06,ratio));fall=float(1-std::pow(.55,ratio));
        std::fill_n(memory,count,0);std::fill_n(gain,count,1);
    }
    template<int I,int O>static void dense(const float* x,float* y,const float* w,const float* b,bool end=false){
        for(int j=0;j<O;j++){
            float v=b[j];for(int i=0;i<I;i++)v+=x[i]*w[j*I+i];
            y[j]=end?std::clamp(v,0.f,1.f):std::max(0.f,v);
        }
    }
    void infer(const Band& power,Band& out){
        using namespace mask_weights;
        float x[B*2]{},h[64],h2[48],m[B],avg=0;
        for(int j=0;j<B;++j){
            for(int k=edges[j];k<edges[j+1];k++)x[j]+=power[k];
            if(edges[j]==edges[j+1] && edges[j]<Bins)x[j]=power[edges[j]];
            x[j]/=std::max(1,edges[j+1]-edges[j]); avg+=x[j]/B;
        }
        for(int j=0;j<B;++j){
            float p=x[j];memory[j]+=update*(p-memory[j]);
            x[j]=.2f*std::clamp(std::log((p+1.e-9f)/(avg+1.e-9f)),-12.f,6.f);
            x[j+B]=.35f*std::clamp(std::log((p+1.e-9f)/(memory[j]+1.e-9f)),-8.f,4.f);
        }
        dense<B*2,64>(x,h,w0,b0);dense<64,48>(h,h2,w1,b1);dense<48,B>(h2,m,w2,b2,true);
        for(int j=0;j<B;++j)gain[j]+=(m[j]-gain[j])*(m[j]>gain[j]?rise:fall);
        for(int j=0;j<B;++j)for(int k=edges[j];k<edges[j+1];k++){
            float t=(k-edges[j]+.5f)/float(edges[j+1]-edges[j])-.5f;
            int other=std::clamp(j+(t>0?1:-1),0,B-1);
            out[k]=std::max(.08f,gain[j]+std::abs(t)*(gain[other]-gain[j]));
        }
    }
};

