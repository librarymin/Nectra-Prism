#pragma once
#include "PrismFFT.h"
#include <atomic>
#include <mutex>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include "Tracking.h"
#include "AutoNoise.h"
#include "Tonal.h"
#include "Speech.h"
#include "Voice.h"

using Knobs=std::array<float,32>;
enum Control {Bypass,Listen,Mix,Background,DeClick,Crackle,Ess,Pop,Adaptive,ClipFix,Ceiling,EssHz,AutoHum,LowCut,Focus,Breath,Mouth,Tail,Squeak,Pick,Keyboard,Mouse,Protect,Trigger,Bias,Decay,Mode,BleedAmount,Lag,GainL,GainR,NeuralVoice};
#include "Desk.h"
#include "Reference.h"
inline constexpr const char* presets[]={"Discord","Dialogue","Guitar DI","Archive"};
inline constexpr Knobs defaults[]={
  {0,0,1,.60f,0,0,0,0,1,0,.92f,.5f,0,0,0,0,0,.20f,0,0,.80f,.80f,.90f,.50f,.50f,.32f,0,0,0,.5f,.5f,0},
  {0,0,1,.4f,.64f,.14f,.42f,.5f,1,0,.92f,.5f,0,0,.55f,.12f,.20f,.43f,0,0,0,0,.90f,.5f,.5f,.32f,2.f/3,0,0,.5f,.5f,1},
  {0,0,1,.28f,.18f,0,0,0,0,0,.92f,.5f,1,0,0,0,0,0,.38f,.12f,0,0,1,.5f,.5f,.32f,0,0,0,.5f,.5f},
  {0,0,1,.5f,.95f,.7f,0,0,0,.8f,.92f,.5f,1,0,0,0,0,0,0,0,0,0,.9f,.5f,.5f,.32f,2.f/3,0,0,.5f,.5f}
};
struct Monitor {
    static constexpr unsigned size=4096;
    struct Pair { std::atomic<float> raw{0},wet{0}; };
    Pair samples[size];
    unsigned write=0;
    std::atomic<unsigned> head{0};
    std::atomic<bool> visible{false};
    void push(float x,float y) noexcept {
        auto& s=samples[write++%(size)];
        s.raw.store(x,std::memory_order_relaxed);
        s.wet.store(y,std::memory_order_relaxed);
    }
};

// The near-future window bounds both the interpolation and mouth-click detector.
template<int Lead> struct WaveRepair {
    float x[512]{},fixed[128]{};
    int write=0,left=0,index=0;
    float at(int k)const{return x[(write+512-Lead+k)&511];}
    float tick(float v,const Knobs& s,float threshold){
        x[write]=v;
        float y=process(s,threshold);write=(write+1)&511;return y;
    }
    float process(const Knobs& s,float threshold){
        if(left>0){--left;return fixed[index++];}
        float a=at(0),b=at(-1),c=at(1);
        // Flat tops of either polarity. Continue slopes from unflattened samples.
        if(s[ClipFix]>0 && std::abs(a)>=threshold && std::abs(a-c)<.00004f && std::abs(a-b)>.00004f){
            int n=2;
            while(n<=std::min(Lead-2,96) && std::abs(at(n)-a)<.00004f)n++;
            float sign=a>=0?1.f:-1.f;
            if(n>=3&&n<=std::min(Lead-2,96)&&sign*(at(-1)-at(-2))>0&&sign*(at(n)-at(n+1))>0){
                float vl=sign*at(-1),vr=sign*at(n);
                float dl=sign*(b-at(-2)),dr=sign*(at(n)-at(n+1));
                for(int i=0;i<n;i++){
                    float t=float(i+1)/(n+1);
                    float u=(1-t)*vl+t*vr+.92f*(n+1)*t*(1-t)*((1-t)*dl+t*dr);
                    float amp=std::clamp(u,std::abs(a),std::abs(a)*1.6f);
                    fixed[i]=at(i)+s[ClipFix]*(amp*sign-at(i));
                }
                left=n-1;index=1;return fixed[0];
            }
        }
        // Bursts of several rapid reversals with smooth low-energy flanks.
        // Cap the range so the shorter lookahead never reads unwritten data.
        if(s[Mouth]>.001f&&std::abs(a-b)>.001f){
            float start=a-b,side=.0004f;
            for(int i=1;i<=8;i++)side=std::max(side,std::abs(at(-i)-at(-i-1)));
            if(std::abs(start)>side*3.4f){
                int changes=0;float prev=start,variation=std::abs(start);
                for(int n=1;n<=std::min(Lead-6,64);n++){
                    float d=at(n)-at(n-1);
                    if(d*prev<0&&std::abs(d)>side*1.6f)changes++;
                    variation+=std::abs(d);prev=d;
                    if(changes<2||n<3||variation<.012f||std::abs(at(n)-b)>.22f*variation)continue;
                    float edge=side;
                    for(int j=0;j<6;j++)edge=std::max(edge,std::abs(at(n+j+1)-at(n+j)));
                    if(edge*3.f*n>variation)continue;
                    for(int i=0;i<n;i++){
                        float t=float(i+1)/(n+1),u=b+(at(n)-b)*t;
                        fixed[i]=at(i)+s[Mouth]*(u-at(i));
                    }
                    index=1;left=n-1;return fixed[0];
                }
            }
        }
        if(s[DeClick]+s[Crackle]<=0)return a;
        float d=a-b;
        if(std::abs(d)<.0005f)return a;
        // Abrupt, reversing slopes with quiet flanks. Reconstruct only the outlier.
        float l=0;
        for(int k=-6;k<0;k++)l=std::max(l,std::abs(at(k)-at(k-1)));
        for(int n=1;n<=7;n++){
            float e=at(n)-at(n-1);
            if(d*e>=0)continue;
            float r=0;
            for(int k=n;k<n+6;k++)r=std::max(r,std::abs(at(k+1)-at(k)));
            float peak=std::min(std::abs(d),std::abs(e)),base=std::max(l,r)+.00025f;
            if(std::abs(at(n)-b)>peak*.58f+base*1.4f)continue;
            float sharp=peak/base;
            float click=s[DeClick]*std::clamp((sharp-3.f)*.4f,0.f,1.f)*std::clamp(peak/.025f,0.f,1.f);
            float grit=s[Crackle]*std::clamp((sharp-1.45f)*1.15f,0.f,1.f);
            float amount=std::max(click,grit);
            if(amount<.005f)continue;
            for(int i=0;i<n;i++){
                float t=float(i+1)/(n+1);
                float line=b+(at(n)-b)*t;
                fixed[i]=at(i)+amount*(line-at(i));
            }
            left=n-1;index=1;return fixed[0];
        }
        return a;
    }
};
template<int Quality> struct ProcessorDSP {
    static_assert(Quality>=0 && Quality<=3);
    static constexpr int log2N=Quality==0?7:Quality==1?9:Quality==2?10:12;
    static constexpr int N=1<<log2N,H=N/4,B=N/2+1;
    static constexpr int lead=Quality==0?16:Quality==1?64:128, advance=Quality==0?16:0;
    static constexpr int latency=N-1+lead-advance+(Quality==0?0:127);
    using C=std::complex<float>;
    using Band=std::array<float,B>;
    using Spectrum=std::array<C,N>;
    struct Calibration {
        Band learned{},sum{};
        // Sorted per bin, built incrementally every 100 ms. Only the prefix
        // completed in this pass is read, including after cancel/restart.
        std::array<std::array<float,20>,B> segments{};
        Tracker<B> tracker;
        AutoNoise<B,N> automatic;
        int period=150,frames=0,result=0;
        bool valid=false,follow=false,learning=false;
        float progress() const{return learning?float(frames)/(period*20):-1;}
        void load(const Band& b,bool ok){
            learned=ok?b:Band{};valid=ok;tracker.restart(learned);
            learning=false;result=0;automatic.reset();
        }
        void learn(){sum={};frames=result=0;learning=true;automatic.reset();}
        void update(const Band& e,bool adaptive,bool deskEnabled){
            if(adaptive!=follow){follow=adaptive;tracker.restart(learned);automatic.reset();}
            if(!learning){
                if(valid&&follow)tracker.update(e,learned,deskEnabled?1:0);
                else if(follow&&!valid)automatic.update(e,std::max(24,period));
                return;
            }
            for(int k=0;k<B;k++)sum[k]+=e[k];
            if(++frames%period)return;
            const int filled=frames/period-1;
            for(int k=0;k<B;k++){
                auto& v=segments[k];
                int j=filled;
                while(j>0&&sum[k]<v[j-1]){v[j]=v[j-1];--j;}
                v[j]=sum[k];sum[k]=0;
            }
            if(filled<19)return;
            // Reject sparse clicks and brief syllables by trimming both tails.
            Band b{};float total=0;
            for(int k=0;k<B;k++){
                const auto& v=segments[k];
                for(int j=2;j<15;j++)b[k]+=v[j]/(13.f*period);
                total+=b[k];
            }
            learning=false;
            if(total<1e-10f){result=-1;return;}
            learned=b;valid=true;tracker.restart(b);result=1;
        }
    } clean;
    ShortPass desk;
    Bleed bleed;
    double sr=48000;
    int pos=0,rev[N]{};
    PrismFFT<N> plan;
    float window[N]{},dry[2][latency+1]{},input[2][N]{},ola[2][N]{};
    float lp[2]{},hpMix=0,hpRate=0,smooth=0,mix=1,listen=0;
    float sibilance=0,plosive=0;
    bool init=true;
    Tonal hum[2];
    WaveRepair<lead> patch[2];int dp=0;float lowHistory=0,essCut=0,popCut=0;
    Band past{},noiseGain{},decay{},prior{},mask{},tailGain{};
    Voice<N> voice; Band voiceGain{};bool voiceActive=false;
    SpeechMask<N> neural;
    float voiceRef=0,breathGain=0,squeakGain=0,pickGain=0,held=0;
    float oldUpper=0,oldBody=0,oldCenter=0,fastBass=0,slowBass=0,burst=0;
    float lpBass[2]{},fastCoef=0,slowCoef=0,bassCoef=0,releaseCoef=0;
    float synthesis[N]{};
    
    Spectrum spec[2]{};
    void prepare(double rate){
        sr=std::clamp(rate,8000.,384000.);
        for(int i=0;i<N;i++){
            window[i]=float(.5-.5*std::cos(6.283185307179586*i/N));
            rev[i]=0;
            for(int j=0;j<log2N;j++)rev[i]=2*rev[i]+((i>>j)&1);
        }
        plan.prepare();
        // Live emits 16 samples earlier. The first 16 taps are outside the
        // available synthesis interval. Renormalize the other overlaps exactly.
        for(int i=0;i<N;i++){
            float sum=0;
            for(int j=i%H;j<N;j+=H)if(j>=advance)sum+=window[j]*window[j];
            synthesis[i]=i<advance?0:window[i]/(sum*N);
        }
        bassCoef=float(1-std::exp(-6.28318530718*104/sr));
        fastCoef=float(1-std::exp(-1/(.005*sr)));
        slowCoef=float(1-std::exp(-1/(.15*sr)));
        releaseCoef=float(std::exp(-1/(.047*sr)));
        hpRate=float(1-std::exp(-6.28318530718*28/sr));
        smooth=float(1-std::exp(-1/(.003*sr)));
        clean.tracker.period=clean.period=std::max(1,int(std::round(.1*sr/H)));
        desk.prepare(sr);for(auto& h:hum)h.prepare(sr);
        reset();
    }
    void reset(){
        desk.reset();bleed.reset();pos=0;init=true;sibilance=plosive=lp[0]=lp[1]=0;
        for(auto& h:hum)h.reset();
        std::memset(input,0,sizeof(input));std::memset(dry,0,sizeof(dry));std::memset(ola,0,sizeof(ola));
        past={};noiseGain.fill(1);lowHistory=essCut=popCut=0;dp=0;patch[0]={};patch[1]={};
        neural.prepare(sr);voice.prepare(sr);voiceGain.fill(1);voiceActive=false;decay={};prior={};mask.fill(1);tailGain.fill(1);
        voiceRef=breathGain=squeakGain=pickGain=held=0;
        oldUpper=oldBody=oldCenter=fastBass=slowBass=burst=0;
        lpBass[0]=lpBass[1]=0;
        clean.load(clean.learned,clean.valid);
    }
    void frame(int nc,const Knobs& s){
        Band p{},gain{};
        for(int c=0;c<nc;c++){
            for(int i=0;i<N;i++)spec[c][rev[i]]=input[c][(pos+i)&(N-1)]*window[i];
            plan.template transform<false>(spec[c].data(),rev);
            for(int k=0;k<B;k++)p[k]+=std::norm(spec[c][k])/nc;
        }
        bool keys=s[Keyboard]>0||s[Mouse]>0;
        clean.update(p,s[Adaptive]>.5f,keys);
        float deskGain[65];
        if constexpr(Quality==0)desk.masks.estimate(p.data(),s,deskGain,desk.refine);
        const bool autoFloor=clean.follow&&!clean.valid&&clean.automatic.valid;
        const auto& floor=autoFloor?clean.automatic.floor:(clean.follow?clean.tracker.estimate:clean.learned);
        const bool enhanced=s[NeuralVoice]>.5f&&(s[Focus]>.0001f||s[Tail]>.0001f);
        if(enhanced){
            if(!voiceActive)voice.prepare(sr);
            voice.infer(p,voiceGain,s[Focus],s[Tail],s[Decay]);
        }else if(s[Focus]>.0001f)neural.infer(p,mask);
        voiceActive=enhanced;
        float low=0,mid=0,high=0,crest=0;
        float body=0,upper=0,sum=0,wide=0,wideRoot=0,centroid=0,edgeFlux=0,hfPeak=0;
        int wideCount=0;
        const float center=3000.f+6000.f*s[EssHz],step=float(sr)/N;
        int binsHigh=0;
        for(int k=1;k<B;k++){
            float f=k*step;
            sum+=p[k];
            if(f>=150&&f<1400)body+=p[k];
            if(f>=1750&&f<=10500){
                upper+=p[k];centroid+=p[k]*f;hfPeak=std::max(hfPeak,p[k]);
                edgeFlux+=std::max(0.f,p[k]-prior[k]);
            }
            if(f>=620&&f<=8000){wide+=p[k];wideRoot+=std::sqrt(p[k]);wideCount++;}
            if(f<120)low+=p[k];
            if(f>=160&&f<3500)mid+=p[k];
            if(f>center*.69f && f<std::min(16500.f,center*1.8f)){
                high+=p[k];crest=std::max(crest,p[k]);binsHigh++;
            }
        }
        const float dt=float(H/sr);
        auto ease=[&](float t){return 1.f-std::exp(-dt/t);};
        auto unit=[](float a){return std::clamp(a,0.f,1.f);};
        float rms=std::sqrt(sum*(16.f/(3.f*N*N)));
        voiceRef=std::max(rms,voiceRef*std::exp(-dt/2.2f));
        float flat=wideRoot*wideRoot/(wideCount*wide+1.e-16f);
        float rel=rms/(voiceRef+1.e-8f);
        bool soft=(rms>.00018f&&rel<.51f&&rel>.014f&&flat>.40f&&upper>body*.42f);
        held=soft?held+dt:0;
        float bt=unit((held-.048f)/.036f)*unit((.51f-rel)/.17f);
        breathGain+=(bt-breathGain)*ease(bt>breathGain?.013f:.008f);
        float hz=centroid/(upper+1.e-12f);
        float move=std::abs(hz-oldCenter);
        float ratio=upper/(body+1.e-8f),onset=edgeFlux/(upper+1.e-9f);
        // String slides tend to have moving, concentrated upper harmonics.
        // Preserve upward broadband attacks unless pick control is requested.
        float narrow=0;
        if(s[Squeak]>0 && upper>1.e-6f){
            float width=std::max(2.f*step,340.f);
            for(int k=1;k<B;k++)if(std::abs(k*step-hz)<width)narrow+=p[k];
        }
        float sliding=unit((ratio-.07f)*4.4f)*unit((narrow/(upper+1.e-12f)-.5f)*2.5f)
            *unit(move/(2.f+dt*1850.f))*unit((upper-1.e-5f)*10000.f);
        if(oldUpper<.09f*upper || oldCenter<1500.f || move>1800)sliding=0;
        squeakGain=std::max(sliding,squeakGain*std::exp(-dt/.032f));
        float strike=unit((onset-.45f)*2.6f)*unit((upper/(oldUpper+1.e-6f)-1.45f)*.38f)
            *unit((body/(oldBody+1.e-6f)-1.f)*1.7f)*unit(rms*480);
        pickGain=std::max(strike,pickGain*std::exp(-dt/.007f));
        oldUpper=upper;oldCenter=hz;oldBody=body;prior=p;
        // Distributed high energy and a high spectral ratio indicate frication.
        float spread=high/(crest*std::max(1,binsHigh)+1.e-10f);
        float sy=std::clamp((high/(mid+.0006f)-.12f)*1.32f,0.f,1.f)
            *std::clamp((spread-.017f)*16.f,0.f,1.f);
        float pl=std::clamp((low/(mid+.18f*high+.0006f)-1.2f)*.64f,0.f,1.f)
            *std::clamp((low/(lowHistory+.001f)-1.45f)*.4f,0.f,1.f);
        lowHistory+=(low-lowHistory)*float(1-std::exp(-H/(.14*sr)));
        auto rescale=[&](float x){return Quality==2?x:1.f-std::pow(1.f-x,float(H)/256);};
        float quick=rescale(.93f),slow=rescale(.31f),avg=rescale(.32f);
        essCut+=(sy-essCut)*rescale(sy>essCut?.87f:.18f);
        popCut+=(pl-popCut)*rescale(pl>popCut?.92f:.16f);
        sibilance=std::max(sibilance*.965f,essCut*s[Ess]);
        plosive=std::max(plosive*.965f,popCut*s[Pop]);
        if constexpr(Quality==0)plosive=std::max(plosive,burst*s[Pop]);
        float roomRelease=1-std::pow(.92f,float(H)/32);
        float roomOpen=1-std::pow(.10f,float(H)/32);
        float deFall=std::exp(-dt*13.81551f/(.15f+1.25f*s[Decay]));
        float bias=std::pow(10.f,(s[Bias]-.5f)*1.5f);
        if(keys && Quality==0){avg=.18f;quick=.85f;slow=.085f;}
        float limit=std::pow(10.f,(autoFloor?-.60f:-1.2f)*s[Background]);
        for(int k=0;k<B;k++){
            float u=p[k];past[k]+=avg*(u-past[k]);
            float gate=1;
            if((clean.valid||autoFloor)&&s[Background]>0){
                float snr=(keys?(.35f*u+.65f*past[k]):(.45f*u+.55f*past[k]))/(floor[k]*bias+1.e-12f);
                gate=limit+(1-limit)*std::clamp(keys?(snr-1.32f)/(snr+.22f):(snr-1.25f)/(snr+1.6f),0.f,1.f);
            }
            noiseGain[k]+=(gate-noiseGain[k])*(gate>noiseGain[k]?quick:slow);
            float f=k*step;
            float essWeight=std::clamp((f/center-.48f)*2.6f,0.f,1.f);
            float popWeight=std::clamp((205.f-f)/90.f,0.f,1.f);
            float trailing=unit((decay[k]-(keys?1.8f:1.5f)*past[k])/(decay[k]+1.e-12f));
            decay[k]=std::max(past[k],decay[k]*deFall);
            float voiceBand=unit((f-85)/130)*unit((4200-f)/2000);
            float strong=unit((p[k]*float(B)/(sum+1.e-12f)-3.f)/16.f);
            float protect=1-.82f*strong*voiceBand;
            float room=1-.87f*s[Tail]*trailing*trailing;
            // Let speech onsets through quickly and attenuate the tail gradually.
            tailGain[k]+=(room-tailGain[k])*(keys?(room>tailGain[k]?roomOpen:roomRelease):1.f);
            float enhancement=enhanced?voiceGain[k]:(1-s[Focus]*(1-mask[k])*protect)*tailGain[k];
            float slideBand=unit((f-1200)/680)*unit((11500-f)/2000)
                *unit((std::max(3.f*step,850.f)-std::abs(f-hz))/360.f);
            float strings=(1-.91f*s[Squeak]*squeakGain*slideBand)*(1-.88f*s[Pick]*pickGain*unit((f-1400)/2200));
            float breaths=1-.86f*s[Breath]*breathGain;
            if constexpr(Quality==0)popWeight=0;
            gain[k]=enhancement*strings*breaths*noiseGain[k]*(1-.90f*s[Ess]*essCut*essWeight)*(1-.95f*s[Pop]*popCut*popWeight);
            if constexpr(Quality==0)gain[k]*=deskGain[k];
        }
        for(int c=0;c<nc;c++){
            for(int k=0;k<N;k++)spec[c][k]*=gain[std::min(k,N-k)];
            plan.template transform<true>(spec[c].data(),rev);
            for(int i=advance;i<N;i++)ola[c][(pos+i)&(N-1)]+=spec[c][i].real()*synthesis[i];
        }
    }
    template<class T> void process(T** in,T** out,int nc,int n,const Knobs& s,Monitor* mon=nullptr,uint64_t silent=0,T** ref=nullptr,int nr=0,uint64_t muted=0){
        bool display=mon&&mon->visible.load(std::memory_order_relaxed);
        float wet=s[Bypass]>.5f?0:s[Mix],delta=s[Bypass]>.5f?0:s[Listen];
        if(init){mix=wet;listen=delta;hpMix=s[LowCut];init=false;}
        bleed.set(false,false,s[BleedAmount],int(std::lround(4800*s[Lag])),s[GainL]*2-1,s[GainR]*2-1);
        const bool repair=s[ClipFix]>0||s[Mouth]>.001f||s[DeClick]>0||s[Crackle]>0;
        float threshold=s[ClipFix]>0?std::pow(10.f,(-18.f+18.f*s[Ceiling])*.05f):1.f;
        for(int i=0;i<n;i++){
            hpMix+=smooth*(s[LowCut]-hpMix);
            float samples[2]{};
            for(int c=0;c<nc;c++){
                float x=(silent&(1ull<<c))?0.f:float(in[c][i]);
                if(!std::isfinite(x))x=0;
                x=std::clamp(x,-32.f,32.f);
                dry[c][dp]=x;
                int side=nr==1?0:c;
                float reference=nr&&ref&&!(muted&(1ull<<side))?safe(float(ref[side][i])):0;
                x-=bleed.take(c,reference,nr!=0);
                auto& wave=patch[c];
                if(repair||wave.left)samples[c]=wave.tick(x,s,threshold);
                else{
                    // Still advance the full history so re-enabling repair is sample-aligned.
                    wave.x[wave.write]=x;samples[c]=wave.at(0);wave.write=(wave.write+1)&511;
                }
            }
            bleed.advance();
            if constexpr(Quality!=0)desk.step(samples,nc,s);
            for(int c=0;c<nc;c++){
                float x=samples[c];
                float y=hum[c].tick(x,s[AutoHum]>.5f);
                lp[c]+=hpRate*(y-lp[c]);input[c][pos]=y-hpMix*lp[c];
            }
            if constexpr(Quality==0){
                // The live FFT lacks bins below 120 Hz. Use an independent
                // stereo-linked bass envelope for low-frequency bursts.
                float energy=0,total=0;
                for(int c=0;c<nc;c++){
                    float y=input[c][pos];lpBass[c]+=bassCoef*(y-lpBass[c]);
                    energy+=lpBass[c]*lpBass[c];total+=y*y;
                }
                fastBass+=fastCoef*(energy-fastBass);
                slowBass+=slowCoef*(energy-slowBass);
                float hit=std::clamp((fastBass/(slowBass+1.e-6f)-3.f)*.18f,0.f,1.f);
                if(energy<total*.42f)hit=0;
                burst=std::max(hit,burst*releaseCoef);
                for(int c=0;c<nc;c++)input[c][pos]-=.94f*s[Pop]*burst*lpBass[c];
            }
            pos=(pos+1)&(N-1);dp=(dp+1)%(latency+1);
            if(pos%H==0)frame(nc,s);
            mix+=smooth*(wet-mix);listen+=smooth*(delta-listen);
            for(int c=0;c<nc;c++){
                float x=dry[c][dp],y=ola[c][(pos+advance)&(N-1)];ola[c][(pos+advance)&(N-1)]=0;
                float z=x+mix*(y-x);
                if(display&&!c)mon->push(x,z);
                out[c][i]=T(z+listen*(x-2*z));
            }
        }
        if(display)mon->head.store(mon->write,std::memory_order_release);
    }
};

inline constexpr const char* qualityName[]={"Monitor","Balanced","HQ","Ultra"};
inline constexpr int latencySamples[]={ProcessorDSP<0>::latency,ProcessorDSP<1>::latency,ProcessorDSP<2>::latency,ProcessorDSP<3>::latency};
struct Bank {
    ProcessorDSP<0> monitor;
    ProcessorDSP<1> balanced;
    ProcessorDSP<2> high;
    ProcessorDSP<3> ultra;
    template<class F> void visit(int m,F f){
        switch(m){case 0:f(monitor);break;case 1:f(balanced);break;case 2:f(high);break;default:f(ultra);}
    }
};
