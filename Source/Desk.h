#pragma once
#include "PrismFFT.h"
#include "DeskVector.h"
#include "DeskWeights.h"
#include "OverlapWeights.h"
#ifndef PRISM_EXPORT_TRAINING
#include "DeskCalibration.h"
#endif
struct Desk {
    float peak21[16]{};
#ifdef PRISM_EXPORT_TRAINING
    float observation[256]{};
#endif
    bool wide=false;
    float fast[16]{},slow[16]{},prev[16]{},history[18][16]{}; int frame=0;
    // Additional past context only. 38 x 32 = 1216 samples (~25 ms at 48 kHz).
    float delayed[38][16]{};int slot=0;
    template<int I,int O>
    void layer(float* y,const float* x,const float* w,const float* b){
#ifdef PRISM_DESK_AVX
        if(wide){prism_cpu::layer<I,O>(y,x,w,b);return;}
#endif
        std::copy_n(b,O,y);
        for(int i=0;i<I;i++)for(int j=0;j<O;j++)y[j]+=x[i]*w[i*O+j];
        for(int j=0;j<O;j++)y[j]=std::max(y[j],0.f);
    }
    static float ratio(float a,float b){
        return std::clamp(.25f*std::log((a+1.e-10f)/(b+1.e-10f)),-3.f,3.f);
    }
    void infer(const float* e,float* out,bool refine){
        using namespace desknet;
        float power[16]{},mean=0,x[160],h[80],g[48];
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
        if(!refine)return;
        float baseline=0;
        for(float v:slow)baseline+=v/16;
        for(int i=0;i<32;i++)x[96+i]=std::min(1.25f,out[i]);
        for(int j=0;j<16;j++){
            x[128+j]=ratio(fast[j],delayed[slot][j]);
            x[144+j]=ratio(slow[j],baseline);delayed[slot][j]=fast[j];
        }
        slot=(slot+1)%38;
        float newer[32];
        layer<160,72>(h,x,overlap18::w0,overlap18::b0);
        layer<72,48>(g,h,overlap18::w1,overlap18::b1);
        layer<48,32>(newer,g,overlap18::w2,overlap18::b2);
        // The small shared 0.21 head uses only past and current spectra.
        // A short decay lets agreement on nearby bands survive a train of clicks.
        float maxNow=0,meanOld=0,meanNew=0,boost=0;
        float base[16],pred[16],score21[16],estimated[16]{};
        for(int j=0;j<16;j++){
            base[j]=std::clamp(out[j]+out[j+16],0.f,1.f);
            pred[j]=std::clamp(newer[j]+newer[j+16],0.f,1.f);
            score21[j]=.25f*base[j]+.75f*pred[j];
            maxNow=std::max(maxNow,score21[j]);
            meanOld+=base[j]/16;meanNew+=pred[j]/16;
            boost+=std::max(0.f,x[j+16])/16;
        }
        for(int j=0;j<16;j++){
#ifdef PRISM_EXPORT_TRAINING
            float* row=observation+j*16;
#else
            float row[16];
#endif
            row[0]=base[j];row[1]=pred[j];row[2]=x[j];row[3]=x[j+16];
            row[4]=x[j+32];row[5]=x[j+48];row[6]=x[j+64];row[7]=x[j+80];
            row[8]=score21[j?j-1:j];row[9]=score21[j<15?j+1:j];
            row[10]=peak21[j];row[11]=maxNow;row[12]=meanOld;row[13]=meanNew;
            row[14]=boost;row[15]=float(j)/15.f;
#ifndef PRISM_EXPORT_TRAINING
            float z[8];
            layer<16,8>(z,row,confidence21::hidden,confidence21::bias);
            float y=confidence21::offset[0];
            for(int i=0;i<8;i++)y+=z[i]*confidence21::output[i];
            estimated[j]=std::clamp(y,0.f,1.f);
#endif
            peak21[j]=std::max(score21[j],peak21[j]*.91f);
        }
        // Upper-band transients help distinguish broadband attacks from
        // voiced onsets. Use a smooth gate, not an absolute level threshold.
        const float air=fast[13]+fast[14]+fast[15];
        const float presence=std::clamp(air*1600.f/(mean+air+1e-9f),0.f,1.f);
        // A high energy speech onset must not be removed just because one
        // detector fired. Bound additional attenuation on uncertain frames.
        for(int j=0;j<16;j++){
            float old=base[j];
            float fresh=pred[j];
            float mix=fresh<old?.79f:std::min(.84f,.21f+1.32f*old);
            float score=old+(fresh-old)*mix;
            float event=std::clamp((score-.40f)*2.f,0.f,1.f);
            const float prior=score*(.86f+.36f*event);
            float w=prior;
            float a=.26f*out[j]+.74f*newer[j],b=.26f*out[j+16]+.74f*newer[j+16];
#ifndef PRISM_EXPORT_TRAINING
            // Remap the learned power fraction through the existing sensitivity
            // curve. Preserve each detector's key/mouse attribution.
            const float certainty=std::clamp((.25f*meanOld+.75f*meanNew-.21f)*3.5f,0.f,1.f);
            float amount=estimated[j];
            float calibrated=amount*(1.22f-.14f*amount);
            float enhanced=calibrated*(.94f+.21f*certainty);
            w+=.72f*(enhanced-w);
            w*=.93f+.07f*certainty;
            const float safe=.92f*prior;
            w=safe+(w-safe)*presence;
#endif
            float factor=std::min(1.1f,w)/(a+b+1.e-10f);
            out[j]=factor*a;out[j+16]=factor*b;
        }

    }
};
struct Impulses {
    Desk net;
    float keyMeter=0,mouseMeter=0,transient[65]{};
    int age=0;
    void estimate(const float *p,const Knobs& s,float *gain,bool refine){
        float m[32]{};
        if(s[Keyboard]>0||s[Mouse]>0)net.infer(p,m,refine);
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
    PrismFFT<128> plan;
    Z spec[2][128]{};
    bool refine=false,vectorized=false;
    void prepare(double rate){
        vectorized=prism_cpu::wide();refine=rate==48000||rate==44100;
        for(int i=0;i<128;i++){
            w[i]=float(.5-.5*std::cos(6.283185307179586*i/128));
            rev[i]=0;
            for(int j=0;j<7;j++)rev[i]=rev[i]*2+((i>>j)&1);
        }
        plan.prepare();
        reset();
    }
    void reset(){pos=0;masks={};masks.net.wide=vectorized;std::memset(x,0,sizeof(x));std::memset(ola,0,sizeof(ola));}
    void step(float* samples,int nc,const Knobs& s){
        for(int c=0;c<nc;c++)x[c][pos]=samples[c];
        pos=(pos+1)&127;
        if(pos%32==0){
            float p[65]{},gain[65]{};
            for(int c=0;c<nc;c++){
                for(int j=0;j<128;j++)spec[c][rev[j]]=x[c][(pos+j)&127]*w[j];
                plan.transform<false>(spec[c],rev);
                for(int j=0;j<65;j++)p[j]+=std::norm(spec[c][j])/nc;
            }
            masks.estimate(p,s,gain,refine);
            for(int c=0;c<nc;c++){
                for(int j=0;j<128;j++)spec[c][j]*=gain[std::min(j,128-j)]-1.f;
                plan.transform<true>(spec[c],rev);
                for(int j=0;j<128;j++)ola[c][(pos+j)&127]+=spec[c][j].real()*w[j]*(2.f/(3*128));
            }
        }
        for(int c=0;c<nc;c++){samples[c]=x[c][pos]+ola[c][pos];ola[c][pos]=0;}
    }
};
