#pragma once
#include "DeskWeights.h"
struct Desk {
    float fast[16]{},slow[16]{},prev[16]{},history[18][16]{}; int frame=0;
    template<int I,int O>
    static void layer(float* y,const float* x,const float* w,const float* b){
        std::copy_n(b,O,y);
        for(int i=0;i<I;i++)for(int j=0;j<O;j++)y[j]+=x[i]*w[i*O+j];
        for(int j=0;j<O;j++)y[j]=std::max(y[j],0.f);
    }
    static float ratio(float a,float b){
        return std::clamp(.25f*std::log((a+1.e-10f)/(b+1.e-10f)),-3.f,3.f);
    }
    void infer(const float* e,float* out){
        using namespace desknet;
        float power[16]{},mean=0,x[96],h[80],g[48];
        for(int j=0;j<16;j++){
            for(int i=edge[j];i<edge[j+1];i++)power[j]+=e[i];
            power[j]/=edge[j+1]-edge[j];mean+=power[j]/16;
        }
        for(int j=0;j<16;j++){
            float u=power[j];
            fast[j]+=.12f*(u-fast[j]);slow[j]+=.012f*(u-slow[j]);
            x[j]=ratio(u,mean);x[j+16]=ratio(u,fast[j]);
            x[j+32]=ratio(u,slow[j]);x[j+48]=ratio(u,prev[j]);prev[j]=u;
            x[j+64]=ratio(u,history[(frame+13)%18][j]);
            x[j+80]=ratio(u,history[frame][j]);history[frame][j]=fast[j];
        }
        frame=(frame+1)%18;
        layer<96,80>(h,x,w0,b0);layer<80,48>(g,h,w1,b1);layer<48,32>(out,g,w2,b2);
    }
};
struct Impulses {
    Desk net;
    float keyMeter=0,mouseMeter=0,transient[65]{};
    int age=0;
    void estimate(const float *p,const Knobs& s,float *gain){
        float m[32]{};
        if(s[Keyboard]>0||s[Mouse]>0)net.infer(p,m);
        float protect=s[Protect],th=.025f+.12f*protect+.18f*(.5f-s[Trigger]);
        th=std::max(0.f,th);
        int j=0;
        keyMeter*=.994f;mouseMeter*=.994f;
        for(int k=0;k<65;k++){
            if(k>=desknet::edge[j+1])j++;
            float u=p[k];
            float key=m[j],mouse=m[j+16];
            if(u>1.e-8f){keyMeter=std::max(keyMeter,key);mouseMeter=std::max(mouseMeter,mouse);}
            float removal=std::clamp((key+mouse-th)/(1-th),0.f,1.f);
            float confidence=removal*(1-protect*.42f*(1-removal));
            float target=(key*s[Keyboard]+mouse*s[Mouse])/(key+mouse+1.e-10f)*confidence;
            if(age<12)target=0;
            transient[k]+=(target-transient[k])*(target>transient[k]?.97f:.60f);
            gain[k]=(1-.98f*transient[k]);
        }
        if(age<100)age++;
    }
};
// For long FFTs the detector still runs every 32 samples. Keep a fixed
// short delay when disabled, so automation never changes this mode's PDC.
struct ShortPass {
    using Z=std::complex<float>;
    Impulses masks;
    float x[2][128]{},ola[2][128]{},w[128]{};
    int pos=0,rev[128]{};
    Z roots[64]{},spec[2][128]{};
    void prepare(){
        for(int i=0;i<128;i++){
            w[i]=float(.5-.5*std::cos(6.283185307179586*i/128));
            rev[i]=0;
            for(int j=0;j<7;j++)rev[i]=rev[i]*2+((i>>j)&1);
            if(i<64)roots[i]=std::polar(1.f,-6.28318530718f*i/128);
        }
        reset();
    }
    void reset(){pos=0;masks={};std::memset(x,0,sizeof(x));std::memset(ola,0,sizeof(ola));}
    void fft(Z* a,bool inverse){
        for(int i=0;i<128;i++)if(i<rev[i])std::swap(a[i],a[rev[i]]);
        for(int n=2;n<=128;n*=2)for(int j=0;j<128;j+=n)for(int k=0;k<n/2;k++){
            auto r=roots[k*128/n],v=a[j+k+n/2]*(inverse?std::conj(r):r);
            a[j+k+n/2]=a[j+k]-v;a[j+k]+=v;
        }
    }
    void step(float* samples,int nc,const Knobs& s){
        for(int c=0;c<nc;c++)x[c][pos]=samples[c];
        pos=(pos+1)&127;
        if(pos%32==0){
            float p[65]{},gain[65]{};
            for(int c=0;c<nc;c++){
                for(int j=0;j<128;j++)spec[c][j]=x[c][(pos+j)&127]*w[j];
                fft(spec[c],false);
                for(int j=0;j<65;j++)p[j]+=std::norm(spec[c][j])/nc;
            }
            masks.estimate(p,s,gain);
            for(int c=0;c<nc;c++){
                for(int j=0;j<128;j++)spec[c][j]*=gain[std::min(j,128-j)]-1.f;
                fft(spec[c],true);
                for(int j=0;j<128;j++)ola[c][(pos+j)&127]+=spec[c][j].real()*w[j]*(2.f/(3*128));
            }
        }
        for(int c=0;c<nc;c++){samples[c]=x[c][pos]+ola[c][pos];ola[c][pos]=0;}
    }
};
