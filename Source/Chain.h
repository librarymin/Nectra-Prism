#pragma once
#include "Restore.h"
// Zero selects the original shared FFT. Serial routes have a marker bit and
// five ordered nibbles (lower three bits = module, bit 3 = bypass).
struct Route{
    static constexpr unsigned flag=1u<<20,standard=flag|0x54321;
    unsigned bits=0;
    int slot(int i)const{return (bits>>(4*i))&15;}
    int id(int i)const{return slot(i)&7;}
    bool off(int i)const{return slot(i)&8;}
    int size()const{int i=0;while(i<5&&id(i))i++;return i;}
    bool has(int n)const{for(int i=0;i<size();i++)if(id(i)==n)return true;return false;}
    bool valid()const{
        if(!bits)return true;
        if(bits<flag||bits>=2*flag)return false;
        unsigned seen=0;
        for(int i=0;i<5;i++){
            if(i>=size()){if(slot(i))return false;continue;}
            unsigned n=id(i);if(n>5||(seen&(1u<<n)))return false;
            seen|=1u<<n;
        }
        return true;
    }
    void put(int i,unsigned n){bits=(bits&~(15u<<(4*i)))|(n<<(4*i));}
    void append(int n){if(bits&&n>0&&n<=5&&!has(n)&&size()<5)put(size(),n);}
    void move(int i,int d){if(i>=0&&i<size()&&i+d>=0&&i+d<size()){int a=slot(i);put(i,slot(i+d));put(i+d,a);}}
    void remove(int i){if(i>=0&&i<size()){for(;i<4;i++)put(i,slot(i+1));put(4,0);}}
    static int cost(int id,int m){return id==1?(m==0?16:m==1?64:128):id==2?127:latencySamples[m];}
    int latency(int m)const{
        if(!bits)return latencySamples[m];
        int d=0;for(int i=0;i<size();i++)d+=cost(id(i),m);return d;
    }
};
inline constexpr const char* moduleLabel[]={"","Wave repair","Keyboard / mouse","Noise / hum / cut","Voice / room","Detail / guitar"};
struct Chain{
    Bank voice,detail;
    ShortPass keys;
    WaveRepair<16> fast[2];
    WaveRepair<64> medium[2];
    WaveRepair<128> slow[2];
    Bleed bleed;
    static constexpr int ring=16384,block=256;
    static_assert(ring>255+3*latencySamples[3]);
    float dry[2][ring]{},aligned[2][block]{},work[2][block]{},mix=1,listen=0,smooth=.01f;
    int pos=0;
    bool init=true;
    void prepare(double sr){
        smooth=float(1-std::exp(-1/(.003*sr)));keys.prepare(sr);
        for(int i=0;i<4;i++)for(Bank* b:{&voice,&detail})b->visit(i,[&](auto& e){e.prepare(sr);});
    }
    void reset(int m){
        for(Bank* b:{&voice,&detail})b->visit(m,[](auto& e){e.reset();});
        for(int c=0;c<2;c++){fast[c]={};medium[c]={};slow[c]={};}
        pos=0;init=true;bleed.reset();keys.reset();std::memset(dry,0,sizeof(dry));
    }
    static Knobs isolate(const Knobs& s,int node,bool bypass){
        Knobs k{};k[Mix]=1;k[Bypass]=bypass;
        auto copy=[&](std::initializer_list<int> fields){for(int j:fields)k[j]=s[j];};
        switch(node){
            case 1:if(!bypass)copy({DeClick,Crackle,ClipFix,Ceiling,Mouth});break;
            case 2:if(!bypass)copy({Keyboard,Mouse,Trigger,Protect});break;
            case 3:copy({Background,Bias,Adaptive,AutoHum,LowCut});break;
            case 4:copy({Focus,Tail,Decay,NeuralVoice});break;
            case 5:copy({Ess,EssHz,Pop,Breath,Squeak,Pick});break;
        }
        return k;
    }
    template<class T,class C>
    void process(C& floor,int m,Route route,T** in,T** out,int nc,int n,const Knobs& s,
          Monitor* mon=nullptr,uint64_t silent=0,T** ref=nullptr,int nr=0,uint64_t muted=0){
        float wet=s[Bypass]>.5f?0:s[Mix],delta=s[Bypass]>.5f?0:s[Listen];
        if(init){mix=wet;listen=delta;init=false;}
        bleed.set(false,false,s[BleedAmount],int(std::lround(4800*s[Lag])),s[GainL]*2-1,s[GainR]*2-1);
        const int delay=route.latency(m);
        const bool visible=mon&&mon->visible.load(std::memory_order_relaxed);
        float *p[]={work[0],work[1]};
        Knobs cfg[5]{};
        for(int i=0;i<route.size();i++)cfg[i]=isolate(s,route.id(i),route.off(i));
        for(int start=0;start<n;start+=block){
            const int count=std::min(block,n-start);
            for(int j=0;j<count;j++){
                for(int c=0;c<nc;c++){
                    int side=nr==1?0:c;
                    float x=(silent&(1ull<<c))?0:safe(float(in[c][start+j]));
                    float r=nr&&ref&&!(muted&(1ull<<side))?safe(float(ref[side][start+j])):0;
                    dry[c][pos]=x;aligned[c][j]=dry[c][(pos+ring-delay)&(ring-1)];
                    work[c][j]=x-bleed.take(c,r,nr!=0);
                }
                bleed.advance();pos=(pos+1)&(ring-1);
            }
            for(int i=0;i<route.size();i++){
                auto& k=cfg[i];
                auto run=[&](auto& e){e.process(p,p,nc,count,k);};
                switch(route.id(i)){
                    case 1:{
                        float lim=std::pow(10.f,(-18+18*k[Ceiling])*.05f);
                        for(int c=0;c<nc;c++)for(int j=0;j<count;j++){
                            auto& x=p[c][j];
                            x=m==0?fast[c].tick(x,k,lim):m==1?medium[c].tick(x,k,lim):slow[c].tick(x,k,lim);
                        }
                        break;
                    }
                    case 2:
                        for(int j=0;j<count;j++){
                            float x[]={p[0][j],nc>1?p[1][j]:0.f};keys.step(x,nc,k);
                            for(int c=0;c<nc;c++)p[c][j]=x[c];
                        }
                        break;
                    case 3:run(floor);break;
                    case 4:voice.visit(m,run);break;
                    case 5:detail.visit(m,run);break;
                }
            }
            for(int j=0;j<count;j++){
                mix+=smooth*(wet-mix);listen+=smooth*(delta-listen);
                for(int c=0;c<nc;c++){
                    float x=aligned[c][j],z=x+mix*(p[c][j]-x);
                    if(visible&&c==0)mon->push(x,z);
                    out[c][start+j]=T(z+listen*(x-2*z));
                }
            }
        }
        if(visible)mon->head.store(mon->write,std::memory_order_release);
    }
};
