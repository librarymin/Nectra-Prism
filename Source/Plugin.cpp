#include "Assistant.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <xmmintrin.h>
#include <thread>
using namespace Steinberg;
using namespace Steinberg::Vst;
constexpr const char* name="Nectra Prism";
constexpr TUID cid=INLINE_UID(0xF22545CB,0xE2C04712,0x94D43591,0xAB224F18);
constexpr const char* vendorName="Nectra";
struct Field{const char *label,*units;double lo,hi;int steps;};
constexpr Field fields[]={
    {"Bypass","",0,1,1},{"Noise only","",0,1,1},{"Mix","%",0,100,0},
    {"Spectral denoise","%",0,100,0},{"De-click","%",0,100,0},
    {"De-crackle","%",0,100,0},{"De-ess","%",0,100,0},
    {"De-plosive","%",0,100,0},{"Adaptive","",0,1,1},
    {"De-clip","%",0,100,0},{"Clip threshold","dB",-18,0,0},
    {"Ess frequency","Hz",3000,9000,0},{"Auto hum","",0,1,1},{"Low cut 28 Hz","",0,1,1},
    {"Speech focus","%",0,100,0},{"Breath control","%",0,100,0},
    {"Mouth de-click","%",0,100,0},{"De-reverb","%",0,100,0},
    {"String squeak","%",0,100,0},{"Pick attack","%",0,100,0},
    {"Keyboard","%",0,100,0},{"Mouse","%",0,100,0},{"Voice protection","%",0,100,0},
    {"Desk sensitivity","%",0,100,0},{"Noise bias","dB",-7.5,7.5,0},{"Room decay","s",.15,1.4,0},
    {"Quality","",0,3,3},{"De-bleed","%",0,100,0},{"Reference delay","samples",0,4800,0},
    {"Left gain","",-1,1,0},{"Right gain","",-1,1,0},
    {"Neural voice","",0,1,1}
};
constexpr int num=32;
static_assert(sizeof(fields)/sizeof(Field)==num);
static const char* option(unsigned id,int choice){if(id==Mode)return qualityName[std::clamp(choice,0,3)];return choice?"On":"Off";}
static double norm(unsigned id,double v){
    if(!std::isfinite(v))return defaults[0][id];
    v=std::clamp(v,0.,1.); int steps=fields[id].steps;
    return steps?std::round(v*steps)/steps:v;
}
static void str16(char16* out,const char* in,int len=128) {
    while(*in && --len>0)*out++=char16(*in++);
    *out=0;
}
#define REFCOUNT \
    std::atomic<uint32> references{1}; \
    uint32 PLUGIN_API addRef() override {return ++references;} \
    uint32 PLUGIN_API release() override {auto r=--references;if(!r)delete this;return r;}
#define BEGIN_QI tresult PLUGIN_API queryInterface(const TUID id,void** out) override { \
    if(!out)return kInvalidArgument; \
    *out=nullptr;
#define GIVE(K,T) if(!std::memcmp(id,K##_iid,16)){*out=static_cast<T*>(this);addRef();return kResultOk;}
#define END_QI return kNoInterface; }
struct Profile{
    uint32 rate=0;
    std::array<float,2049> noise{};
};
struct State {
    uint32 tag=0x4e500a01,reserved=0;
    double control[31]{}; // reserved = (route << 1) | neural
    Profile profiles[4]{};
};
// Order 0..26 is the shared editor / plug-in schema. Routing stays local.
struct Preset {uint32 magic=0x51545034,variant=13;double v[28]{};uint32 route=0,padding=0;};
static_assert(sizeof(Preset)==240);
static bool validPreset(Preset& f,unsigned bytes){
    if(f.magic!=0x51545034)return false;
    if(bytes==120&&f.variant==5){
        int map[]={0,1,2,3,20,21,17,22,8,23,24,25,12,13};
        Preset n{};
        for(int i=0;i<27;i++)n.v[i]=defaults[0][i];
        for(int i=0;i<14;i++)n.v[map[i]]=f.v[i];
        f=n;
    }else if((bytes==120&&f.variant==6)||(bytes==168&&f.variant==7)){
        if(f.variant==6)std::fill_n(f.v+14,6,0.);
        for(int j=20;j<=26;j++)f.v[j]=defaults[1][j];
        f.variant=11;f.v[27]=0;
    }else if(bytes==224&&f.variant==10){f.variant=11;f.v[27]=0;}else if(bytes==232&&f.variant==11){f.route=0;}
    else if(bytes!=sizeof(f)||f.variant!=13)return false;
    if(bytes<240)f.route=0;
    f.variant=13;
    if(!Route{f.route}.valid()||f.padding)return false;
    for(double v:f.v)if(!std::isfinite(v)||v<0||v>1)return false;
    return true;
}
struct Guard {
    unsigned before=_mm_getcsr();
    Guard(){_mm_setcsr(before|0x8040);}
    ~Guard(){_mm_setcsr(before);}
};
// Only the non-rendering lifecycle and state transfer functions may wait.
// The render path tries at most once at each of its two exchange points.
// Releasing an atomic flag does not wake a kernel mutex waiter.
struct StateGate {
    std::atomic_flag busy=ATOMIC_FLAG_INIT;
    bool try_lock() noexcept{return !busy.test_and_set(std::memory_order_acquire);}
    void unlock() noexcept{busy.clear(std::memory_order_release);}
    void lock() noexcept{while(!try_lock())std::this_thread::yield();}
};
static_assert(std::atomic<double>::is_always_lock_free && std::atomic<float>::is_always_lock_free);
struct Processor final : IComponent,IAudioProcessor,IEditController,IProcessContextRequirements {
    REFCOUNT
    BEGIN_QI
        GIVE(FUnknown,IComponent) GIVE(IPluginBase,IComponent) GIVE(IComponent,IComponent)
        GIVE(IAudioProcessor,IAudioProcessor) GIVE(IEditController,IEditController)
        GIVE(IProcessContextRequirements,IProcessContextRequirements)
    END_QI
    Capture capture;
    Bank bank;
    Chain chain;
    std::atomic<unsigned> layout{0};
    Route running{};
    Route route()const{return Route{layout.load()};}
    void applyRoute(Route next){
        if(!next.valid())return;
        int d=route().latency(mode());
        layout=next.bits;profileEdited=true;
        if(handler&&next.latency(mode())!=d)handler->restartComponent(kLatencyChanged);
    }
    int activeMode=-1,refCount=2;
    std::atomic<bool> linked{false};
    std::atomic<float> keys{0},mouse{0};
    int mode()const{return std::clamp(int(std::lround(3*param[Mode].load())),0,3);}
    void notifyChange(int previous){
        if(handler && route().latency(previous)!=route().latency(mode()))handler->restartComponent(kLatencyChanged);
    }
    std::atomic<float> essMeter{0},popMeter{0};
    Monitor monitor;
    std::atomic<double> param[num]{};
    std::atomic<double> rate{48000};

    std::atomic<int> command{0},status{0};
    std::atomic<float> progress{-1};
    std::atomic<bool> profileEdited{false},autoProfile{false};
    IComponentHandler* handler=nullptr;
    int nc=2;
    StateGate stateLock;
    Knobs current{};
    void snapshotKnobs() noexcept{
        for(int j=0;j<num;j++)current[j]=float(param[j].load(std::memory_order_relaxed));
    }
    State saved;
    bool restore=false;
    Processor(){for(int i=0;i<num;++i)param[i]=defaults[0][i];}
    ~Processor(){setComponentHandler(nullptr);}
    tresult PLUGIN_API initialize(FUnknown*) override {return kResultOk;}
    tresult PLUGIN_API terminate() override {return setComponentHandler(nullptr);}
    tresult PLUGIN_API getControllerClassId(TUID id) override {if(id)std::memset(id,0,16);return kResultFalse;}
    tresult PLUGIN_API setIoMode(IoMode) override{return kResultOk;}
    int32 PLUGIN_API getBusCount(MediaType t,BusDirection d) override{return t!=kAudio?0:d==kInput?2:d==kOutput?1:0;}
    tresult PLUGIN_API getBusInfo(MediaType t,BusDirection d,int32 i,BusInfo& b) override{
        if(i<0||i>=getBusCount(t,d))return kInvalidArgument;
        b={};b.mediaType=t;b.direction=d;b.channelCount=i?refCount:nc;
        b.busType=i?kAux:kMain;b.flags=i?0:BusInfo::kDefaultActive;
        str16(b.name,i?"Reference":d==kInput?"Target":"Output");return kResultOk;
    }
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&,RoutingInfo&) override{return kNotImplemented;}
    tresult PLUGIN_API activateBus(MediaType t,BusDirection d,int32 i,TBool on) override{
        if(i<0||i>=getBusCount(t,d))return kInvalidArgument;
        if(i==1)linked=on!=0;
        return kResultOk;
    }
    void recall(int m){
        auto& data=saved.profiles[m];
        bool ok=data.rate!=0&&data.rate==uint32(rate.load());
        bank.visit(m,[&](auto& engine){
            if(m!=activeMode||restore){engine.reset();chain.reset(m);}
            auto noise=engine.clean.learned;
            std::copy_n(data.noise.begin(),noise.size(),noise.begin());
            engine.clean.load(noise,ok);
        });
        running=route();activeMode=m;status=ok?1:0;autoProfile=false;progress=-1;restore=false;
    }
    tresult PLUGIN_API setActive(TBool active) override{
        if(active){
            chain.prepare(rate.load());
            for(int i=0;i<4;i++)bank.visit(i,[&](auto& core){core.prepare(rate.load());});
            std::lock_guard<StateGate> guard(stateLock);
            activeMode=-1;recall(mode());snapshotKnobs();
        }else activeMode=-1;
        return kResultOk;
    }
    tresult PLUGIN_API setState(IBStream* stream) override{
        State s{};int32 n=0;
        if(!stream||stream->read(&s,sizeof(s),&n)!=kResultOk||n!=sizeof(s)||s.tag!=State{}.tag)return kResultFalse;
        if(!Route{s.reserved>>1}.valid())return kResultFalse;
        for(double u:s.control)if(!std::isfinite(u)||u<0||u>1)return kResultFalse;
        for(auto& data:s.profiles)for(float v:data.noise)if(!(v>=0&&v<1.e12f))return kResultFalse;
        int old=route().latency(mode());
        {
            std::lock_guard<StateGate> guard(stateLock);
            for(int i=0;i<31;i++)param[i]=norm(i,s.control[i]);
            param[NeuralVoice]=(s.reserved&1)?1:0;layout=s.reserved>>1;
            saved=s;restore=true;command=0;profileEdited=false;
        }
        if(handler&&old!=route().latency(mode()))handler->restartComponent(kLatencyChanged);
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* stream) override{
        if(!stream)return kInvalidArgument;
        State s{};
        {
            std::lock_guard<StateGate> guard(stateLock);
            s=saved;
            for(int i=0;i<31;i++)s.control[i]=param[i].load();
            s.reserved=(layout.load()<<1)|(param[NeuralVoice]>.5?1u:0u);
        }
        int32 wrote=0;
        return stream->write(&s,sizeof(s),&wrote)==kResultOk&&wrote==sizeof(s)?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API setComponentState(IBStream* s) override{return setState(s);}
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* a,int32 x,SpeakerArrangement* b,int32 y) override{
        auto valid=[](SpeakerArrangement s){return s==SpeakerArr::kMono||s==SpeakerArr::kStereo;};
        if(!a||!b||(x!=1&&x!=2)||y!=1||a[0]!=b[0]||!valid(a[0])||(x==2&&a[1]!=0&&!valid(a[1])))return kResultFalse;
        nc=a[0]==SpeakerArr::kMono?1:2;refCount=x==2&&a[1]==SpeakerArr::kMono?1:2;
        if(x==1||!a[1])linked=false;
        return kResultOk;
    }
    tresult PLUGIN_API getBusArrangement(BusDirection d,int32 i,SpeakerArrangement& a) override{
        if(i<0||i>=getBusCount(kAudio,d))return kInvalidArgument;
        a=(i?refCount:nc)==1?SpeakerArr::kMono:SpeakerArr::kStereo;return kResultOk;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override{return size==kSample32||size==kSample64?kResultOk:kResultFalse;}
    uint32 PLUGIN_API getLatencySamples() override{return route().latency(mode());}
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override{
        if(!(setup.sampleRate>=8000 && setup.sampleRate<=384000)||canProcessSampleSize(setup.symbolicSampleSize)!=kResultOk)return kResultFalse;
        rate=setup.sampleRate;return kResultOk;
    }
    tresult PLUGIN_API setProcessing(TBool enabled) override{if(enabled){if(activeMode>=0){chain.reset(activeMode);bank.visit(activeMode,[](auto& e){e.reset();});}progress=-1;}return kResultOk;}
    uint32 PLUGIN_API getProcessContextRequirements() override{return 0;}
    uint32 PLUGIN_API getTailSamples() override{return route().latency(mode());}
    template<class T,class Core> void render(Core& e,T** in,T** out,T** ref,int nr,int n,const Knobs& s,uint64 silent,uint64 rm) {
        if(!in||!out)return;
        for(int c=0;c<nc;c++)if(!in[c]||!out[c])return;
        if(!linked||!ref||(nr!=1&&nr!=2))nr=0;
        for(int j=0;j<nr;j++)if(!ref[j])nr=0;
        capture.tick(in,nc,n,rate.load(),silent);
        if(running.bits)chain.process(e,activeMode,running,in,out,nc,n,s,&monitor,silent,ref,nr,rm);
        else e.process(in,out,nc,n,s,&monitor,silent,ref,nr,rm);
    }
    tresult PLUGIN_API process(ProcessData& d) override{
        Guard ftz;
        if(auto* q=d.inputParameterChanges)for(int i=0;i<q->getParameterCount();++i){
            auto* curve=q->getParameterData(i);
            if(!curve||curve->getPointCount()<=0)continue;
            int32 offset=0;double v=0;
            if(curve->getPoint(curve->getPointCount()-1,offset,v)==kResultOk){auto id=curve->getParameterId();if(id<num)param[id]=norm(id,v);}
        }
        // VST3 permits parameter-only flushes with no audio buses.
        if(d.numSamples==0)return kResultOk;
        if(d.numSamples<0||activeMode<0||!d.inputs||!d.outputs||
           (d.numInputs!=1&&d.numInputs!=2)||d.numOutputs!=1||
           (d.symbolicSampleSize!=kSample32&&d.symbolicSampleSize!=kSample64))return kResultFalse;
        auto& in=d.inputs[0];auto& out=d.outputs[0];
        if(in.numChannels!=nc||out.numChannels!=nc)return kResultFalse;
        auto complete=[&](auto** channels){
            if(!channels)return false;
            for(int c=0;c<nc;c++)if(!channels[c])return false;
            return true;
        };
        if(d.symbolicSampleSize==kSample32){
            if(!complete(in.channelBuffers32)||!complete(out.channelBuffers32))return kResultFalse;
        }else if(!complete(in.channelBuffers64)||!complete(out.channelBuffers64))return kResultFalse;
        {
            std::unique_lock<StateGate> guard(stateLock,std::try_to_lock);
            if(guard.owns_lock()){
                int m=mode();
                if(restore||m!=activeMode)recall(m);
                auto desired=route();
                if(desired.bits!=running.bits){
                    running=desired;chain.reset(m);bank.visit(m,[](auto& e){e.reset();});progress=-1;
                }
                switch(command.exchange(0)){
                    case 1:if(!running.bits||running.has(3))bank.visit(m,[](auto& e){e.clean.learn();});break;
                    case 2:saved.profiles[m]={};recall(m);profileEdited=true;break;
                }
                snapshotKnobs();
            }
        }
        // If the host is transferring a state, keep the last complete settings
        // together with their matching DSP history, route and quality for this block.
        const Knobs& s=current;
        auto* ref=d.numInputs==2?d.inputs+1:nullptr;
        int nr=ref?ref->numChannels:0;uint64 rm=ref?ref->silenceFlags:0;
        uint64 silent=in.silenceFlags;out.silenceFlags=0;
        bank.visit(activeMode,[&](auto& engine){
            if(d.symbolicSampleSize==kSample32)render(engine,in.channelBuffers32,out.channelBuffers32,ref?ref->channelBuffers32:nullptr,nr,d.numSamples,s,silent,rm);
            else render(engine,in.channelBuffers64,out.channelBuffers64,ref?ref->channelBuffers64:nullptr,nr,d.numSamples,s,silent,rm);
            essMeter=engine.sibilance;popMeter=engine.plosive;
            keys=engine.desk.masks.keyMeter;mouse=engine.desk.masks.mouseMeter;
            if(running.bits){
                chain.detail.visit(activeMode,[&](auto& v){essMeter=v.sibilance;popMeter=v.plosive;});
                keys=chain.keys.masks.keyMeter;mouse=chain.keys.masks.mouseMeter;
            }
            progress=engine.clean.progress();
            autoProfile=engine.clean.follow&&!engine.clean.valid&&engine.clean.automatic.valid;
            if(engine.clean.result){
                std::unique_lock<StateGate> guard(stateLock,std::try_to_lock);
                if(guard.owns_lock()&&!restore){
                    if(engine.clean.result>0){
                        auto& profile=saved.profiles[activeMode];
                        profile.rate=uint32(rate.load());
                        std::copy(engine.clean.learned.begin(),engine.clean.learned.end(),profile.noise.begin());
                        profileEdited=true;
                    }
                    status=engine.clean.result;engine.clean.result=0;
                }
            }
        });
        return kResultOk;
    }
    int32 PLUGIN_API getParameterCount() override{return num;}
    tresult PLUGIN_API getParameterInfo(int32 i,ParameterInfo& info) override{
        if(i<0||i>=num)return kInvalidArgument;
        const auto& f=fields[i]; info={};info.id=i;
        str16(info.title,f.label);str16(info.shortTitle,f.label);str16(info.units,f.units);
        info.defaultNormalizedValue=defaults[0][i];info.stepCount=f.steps;
        info.flags=i==Mode?0:ParameterInfo::kCanAutomate;
        if(i==Bypass)info.flags|=ParameterInfo::kIsBypass;
        if(f.steps>1)info.flags|=ParameterInfo::kIsList;
        return kResultOk;
    }
    tresult PLUGIN_API getParamStringByValue(ParamID id,ParamValue v,String128 text) override{
        if(id>=num||!text)return kInvalidArgument;
        char tmp[64]{}; double x=normalizedParamToPlain(id,v);
        if(fields[id].steps)str16(text,option(id,int(x)));
        else{std::snprintf(tmp,sizeof(tmp),"%.1f",x);str16(text,tmp);}
        return kResultOk;
    }
    tresult PLUGIN_API getParamValueByString(ParamID id,TChar* text,ParamValue& v) override{
        if(id>=num||!text)return kInvalidArgument;
        char tmp[64]{};
        for(int i=0;i<63&&text[i];i++)tmp[i]=char(text[i]);
        int steps=fields[id].steps;
        if(steps)for(int k=0;k<=steps;++k)if(!std::strcmp(tmp,option(id,k))){v=double(k)/steps;return kResultOk;}
        char* end=nullptr;double x=std::strtod(tmp,&end);
        if(end==tmp||!std::isfinite(x))return kResultFalse;
        v=plainParamToNormalized(id,x);return kResultOk;
    }
    double PLUGIN_API normalizedParamToPlain(ParamID id,double v) override{
        if(id>=num)return 0;
        auto& f=fields[id];return f.lo+norm(id,v)*(f.hi-f.lo);
    }
    double PLUGIN_API plainParamToNormalized(ParamID id,double v) override{
        if(id>=num)return 0;
        auto& f=fields[id];return norm(id,(v-f.lo)/(f.hi-f.lo));
    }
    double PLUGIN_API getParamNormalized(ParamID id) override{return id<num?param[id].load():0;}
    tresult PLUGIN_API setParamNormalized(ParamID id,double v) override{
        if(id>=num)return kInvalidArgument;
        int previous=mode();param[id]=norm(id,v);if(id==Mode)notifyChange(previous);return kResultOk;
    }
    tresult PLUGIN_API setComponentHandler(IComponentHandler* next) override{
        if(next)next->addRef();
        if(handler)handler->release();
        handler=next;return kResultOk;
    }
    IPlugView* PLUGIN_API createView(FIDString type) override;
};
#ifdef _WIN32
#include "Editor.h"
extern "C" SMTG_EXPORT_SYMBOL bool InitDll(){return true;}
extern "C" SMTG_EXPORT_SYMBOL bool ExitDll(){return true;}
#else
IPlugView* Processor::createView(FIDString){return nullptr;}
extern "C" SMTG_EXPORT_SYMBOL bool ModuleEntry(void*){return true;}
extern "C" SMTG_EXPORT_SYMBOL bool ModuleExit(){return true;}
#endif
struct Factory final : IPluginFactory2 {
    REFCOUNT
    BEGIN_QI
        GIVE(FUnknown,IPluginFactory2) GIVE(IPluginFactory,IPluginFactory) GIVE(IPluginFactory2,IPluginFactory2)
    END_QI
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* f) override{
        if(!f)return kInvalidArgument;
        *f=PFactoryInfo(vendorName,"","",0);return kResultOk;
    }
    int32 PLUGIN_API countClasses() override{return 1;}
    tresult PLUGIN_API getClassInfo(int32 n,PClassInfo* f) override{
        if(!f||n)return kInvalidArgument;
        *f=PClassInfo(cid,PClassInfo::kManyInstances,kVstAudioEffectClass,name);return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2(int32 n,PClassInfo2* f) override{
        if(!f||n)return kInvalidArgument;
        *f=PClassInfo2(cid,PClassInfo::kManyInstances,kVstAudioEffectClass,name,0,"Fx|Restoration",vendorName,"1.0.0-RC1",kVstVersionString);return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString c,FIDString id,void** out) override{
        if(!out||!c||!id)return kInvalidArgument;
        *out=nullptr;if(std::memcmp(c,cid,16))return kNoInterface;
        auto* p=new(std::nothrow) Processor;
        if(!p)return kOutOfMemory;
        auto r=p->queryInterface(id,out);p->release();return r;
    }
};
extern "C" SMTG_EXPORT_SYMBOL IPluginFactory* PLUGIN_API GetPluginFactory(){return new(std::nothrow) Factory;}
