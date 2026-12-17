#pragma once
#include "Chain.h"
// Streaming statistics only. No dynamic allocation or retained audio clips.
// One state per input channel, so polarity cancellation cannot hide defects.
struct ScanChannel {
    float lp=0,bass=0,last=0,prev=0,prior=0,peak=0,clipLevel=1;
    double e=0,treble=0,lower=0,fast=0,body=0,block=0,ref=0;
    double si[2]{},co[2]{};
    int hits[2]{},events=0,clicks=0,flats=0,plateau=0,cool=0,quiet=0;
    int harsh=0,boom=0;
    float peak5=0,hist[16]{};int at=0;
};
struct ScanReport {
    int samples=0,hum=0,clicks=0,flat=0,bursts=0,harsh=0,boom=0,windows=0;
    float rate=48000,peak=-120,floor=-120,loud=-120,clip=1;
    float seconds()const{return samples/rate;}
    bool valid()const{return samples>=rate*.30f&&peak>-76;}
};
struct Analyzer {
    ScanChannel a[2];
    double sr=48000,cosine[2]{},sine[2]{},cs[2]{1,1},sn[2]{};
    int total=0,channels=1,tick=0,period=0,unit=240,part=0,frames=0,half=0,humWindows=0,used=0;
    int hist[121]{};
    float highCut=0,bassCut=0;
    void start(double rate,int nc){
        *this=Analyzer{};
        sr=std::clamp(rate,8000.,384000.);channels=std::clamp(nc,1,2);
        unit=int(std::round(.005*sr));period=int(std::round(sr*.5));
        for(int k=0;k<2;k++){
            double w=6.283185307179586*(50+10*k)/sr;
            cosine[k]=std::cos(w);sine[k]=std::sin(w);
        }
        highCut=float(-std::expm1(-6.28318530718*3600/sr));
        bassCut=float(-std::expm1(-6.28318530718*105/sr));
    }
    static float db(double p){return float(10*std::log10(std::max(p,1.e-12)));}
    int quantile(float f)const{
        int n=std::max(1,int(std::ceil(f*used)));
        for(int i=0;i<=120;i++)if((n-=hist[i])<=0)return i-120;
        return -120;
    }
    template<class T>void push(T** in,int n,uint64_t silent=0){
        for(int i=0;i<n;i++){
            for(int c=0;c<channels;c++){
                auto& v=a[c];float x=!in||!in[c]||(silent&(1ull<<c))?0:safe(float(in[c][i]));
                float u=std::abs(x);
                v.peak=std::max(v.peak,u);v.peak5=std::max(v.peak5,u);
                double p=double(x)*x;
                v.fast+=p;v.e+=p;v.block+=p;
                v.lp+=highCut*(x-v.lp);v.bass+=bassCut*(x-v.bass);
                v.treble+=(x-v.lp)*(x-v.lp);v.lower+=v.bass*v.bass;
                for(int k=0;k<2;k++){v.si[k]+=x*sn[k];v.co[k]+=x*cs[k];}
                if(v.cool>0)--v.cool;
                v.hist[v.at++&15]=x;v.at&=15;
                auto lag=[&](int z){return v.hist[(v.at+15-z)&15];};
                float l=lag(6)-lag(7),r=lag(6)-lag(5),sharp=std::min(std::abs(l),std::abs(r));
                if(!v.cool&&l*r>0&&sharp>.035f&&std::abs(lag(5)-lag(7))<.55f*sharp){
                    float flank=.00025f;
                    for(int j=1;j<6;j++)flank=std::max({flank,std::abs(lag(6+j)-lag(7+j)),std::abs(lag(6-j)-lag(5-j))});
                    if(sharp>flank*2.7f){++v.clicks;v.cool=int(sr*.002);}
                }
                if(u>.12f&&std::abs(x-v.last)<1.e-6f)++v.plateau;
                else{
                    if(v.plateau>=2&&v.plateau<=95&&std::abs(x)<std::abs(v.last)-.00003f){
                        ++v.flats;v.clipLevel=std::min(v.clipLevel,std::abs(v.last));
                    }
                    v.plateau=0;
                }
                v.prior=v.prev;v.prev=v.last;v.last=x;
            }
            for(int k=0;k<2;k++){
                double z=cs[k]*cosine[k]-sn[k]*sine[k];
                sn[k]=sn[k]*cosine[k]+cs[k]*sine[k];cs[k]=z;
            }
            ++total;
            if(++tick==unit){
                tick=0;
                for(int c=0;c<channels;c++){
                    auto& v=a[c];double power=v.fast/unit;
                    if(v.quiet>0)--v.quiet;
                    if(!v.quiet&&total>unit*5&&v.peak5>.022f&&power>9*(v.ref+1.e-7)&&
                       v.peak5*v.peak5>power*7.5){
                        v.events++;v.quiet=10;
                    }
                    v.ref+=.21*(power-v.ref);v.fast=0;v.peak5=0;
                }
                if(++part==20){
                    double e=0;
                    for(int c=0;c<channels;c++){
                        auto& v=a[c];double rms=v.e/(unit*20);
                        e+=rms;
                        if(v.treble>.29*v.e&&rms>6.e-5)++v.harsh;
                        if(v.lower>.74*v.e&&rms>.0005&&rms>4*(v.body+1.e-8)&&frames>0)++v.boom;
                        v.body=rms;v.e=v.treble=v.lower=0;
                    }
                    e/=channels;
                    if(e>1.e-10){++hist[std::clamp(int(std::round(db(e)))+120,0,120)];++used;}
                    part=0;frames++;
                }
            }
            if(++half==period){
                for(int c=0;c<channels;c++){
                    auto& v=a[c];
                    for(int k=0;k<2;k++){
                        double tone=2*(v.si[k]*v.si[k]+v.co[k]*v.co[k])/period;
                        if(tone>.018*v.block&&tone/period>1.e-8)++v.hits[k];
                        v.si[k]=v.co[k]=0;
                    }
                    v.block=0;
                }
                half=0;humWindows++;sn[0]=sn[1]=0;cs[0]=cs[1]=1;
            }
        }
    }
    ScanReport report()const{
        ScanReport r;r.rate=float(sr);r.samples=total;r.windows=frames;
        r.floor=used*10<frames*9?-120:quantile(.14f);r.loud=quantile(.85f);
        int bin=int(r.floor)+120;
        if(bin>0&&bin<120&&hist[bin-1]+hist[bin]+hist[bin+1]<std::max(3,(used+5)/6))
            r.floor=-120;
        int best=0;
        for(int c=0;c<channels;c++){
            auto& v=a[c];
            for(int k=0;k<2;k++)if(v.hits[k]>=2&&v.hits[k]>best&&v.hits[k]*3>=humWindows){
                r.hum=50+10*k;best=v.hits[k];
            }
            r.clicks=std::max(r.clicks,v.clicks);r.bursts=std::max(r.bursts,v.events);
            r.flat=std::max(r.flat,v.flats);r.clip=std::min(r.clip,v.clipLevel);
            r.peak=std::max(r.peak,db(v.peak*v.peak));r.harsh=std::max(r.harsh,v.harsh);r.boom=std::max(r.boom,v.boom);
        }
        return r;
    }
};
struct Proposal {
    Knobs k{};
    Route route{};
    bool noise=false,desk=false;
    int count=0;
    int latency()const{return route.latency(int(std::round(k[Mode]*3)));}
    static Proposal make(const ScanReport& r,int task,int power){
        Proposal p;auto& s=p.k;
        bool live=task==0,voice=task==1,guitar=task==2,archive=task==3;
        float strength=power==0?.65f:power==2?1.24f:1.f;
        auto scale=[&](float x){return std::round(std::clamp(x*strength,0.f,.98f)*100)*.01f;};
        s[Mix]=1;s[EssHz]=.5f;s[Ceiling]=.92f;s[Protect]=.92f;s[Trigger]=.48f;
        s[Bias]=.50f;s[Decay]=.32f;s[Mode]=live||guitar?0:2.f/3;
        s[GainL]=s[GainR]=.5f;
        if(!r.valid())return p;
        p.noise=r.windows>=7&&r.floor>-76&&r.floor<-23&&r.loud-r.floor>=12;
        p.desk=(live||voice)&&r.bursts>=3&&r.bursts>=r.seconds()*.75f;
        if(r.flat){s[ClipFix]=scale(.74f);s[Ceiling]=std::clamp(std::floor((20*std::log10(r.clip)+18)*100/18-1)*.01f,0.f,1.f);}
        if(r.clicks)s[DeClick]=scale(guitar?.25f:archive?.85f:.65f);
        if(p.desk){s[Keyboard]=scale(live?.76f:.54f);s[Mouse]=scale(live?.76f:.54f);}
        if(p.noise){
            s[Background]=scale(std::clamp(.54f+(r.floor+48)*.010f,.22f,.72f)*(guitar?.52f:1.f));
            s[Adaptive]=guitar?0:1;
        }
        if(r.hum)s[AutoHum]=1;
        // Speech processing is an intent-based preference, not an RT60 estimate.
        if(voice||(live&&p.noise&&r.loud-r.floor<23)){
            s[NeuralVoice]=1;s[Focus]=scale(voice?.48f:.29f);s[Tail]=scale(voice?.35f:.19f);
        }
        if(!guitar&&r.harsh>=2&&(voice||archive||p.desk||p.noise)&&r.harsh*2<r.windows)s[Ess]=scale(.29f);
        if(!guitar&&r.boom)s[Pop]=scale(.33f);
        Route order{Route::flag};
        if(s[ClipFix]||s[DeClick])order.append(1);
        if(r.hum)order.append(3);
        if(p.desk)order.append(2);
        if(p.noise)order.append(3);
        if(s[Focus]||s[Tail])order.append(4);
        if(s[Ess]||s[Pop])order.append(5);
        p.count=order.size();
        if((voice||archive)&&p.count>0)p.route=order;
        return p;
    }
};
// The UI requests a scan, and the audio thread writes only during Collect.
// The published snapshot is immutable until the UI requests another scan.
struct Capture {
    enum {Idle,Request,Collect,Done,Cancel};
    std::atomic<int> phase{Idle},percent{0};
    Analyzer meter;
    ScanReport snapshot;
    bool start(){
        int old=phase.load();
        if(old!=Idle&&old!=Done)return false;
        percent=0;return phase.compare_exchange_strong(old,Request);
    }
    void cancel(){
        int old=phase.load();
        while(old==Collect||old==Request){
            if(phase.compare_exchange_weak(old,old==Request?Idle:Cancel))return;
        }
    }
    template<class T>void tick(T** in,int nc,int n,double sr,uint64_t silent){
        int state=phase.load();
        if(state==Cancel){phase=Idle;return;}
        if(state==Request){
            if(!phase.compare_exchange_strong(state,Collect))return;
            meter.start(sr,nc);
        }else if(state!=Collect)return;
        if(sr!=meter.sr||meter.channels!=nc){phase=Idle;return;}
        int goal=int(5*sr);
        meter.push(in,std::min(n,goal-meter.total),silent);
        percent=int(100.*meter.total/goal);
        if(meter.total>=goal){
            snapshot=meter.report();int expected=Collect;
            if(!phase.compare_exchange_strong(expected,Done))phase=Idle;
        }
    }
};
