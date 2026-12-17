// Test the shared component + controller using the VST3 stream interface.
#include "Plugin.cpp"
#include <vector>
#include <stdexcept>
#include <random>
#include <iostream>
struct Memory final: IBStream{
    REFCOUNT
    BEGIN_QI GIVE(IBStream,IBStream) GIVE(FUnknown,IBStream) END_QI
    std::vector<unsigned char> bytes;
    int32 pos=0;
    tresult PLUGIN_API write(void* buf,int32 n,int32* w) override{
        bytes.resize(pos+n);std::memcpy(bytes.data()+pos,buf,n);
        pos+=n;if(w)*w=n;return kResultOk;
    }
    tresult PLUGIN_API read(void* buf,int32 n,int32* r) override{
        if(pos+n>int(bytes.size()))return kResultFalse;
        std::memcpy(buf,bytes.data()+pos,n);pos+=n;if(r)*r=n;return kResultOk;
    }
    tresult PLUGIN_API seek(int64,int32,int64*) override{return kNotImplemented;}
    tresult PLUGIN_API tell(int64* r) override{*r=pos;return kResultOk;}
};
#define check(test) do { if(!(test)){std::cerr<<"Failure on line "<<__LINE__<<" "<<#test<<std::endl; throw std::runtime_error("VST3 check failed");} }while(0)
#include <memory>
#include <fstream>
#include <chrono>
struct Handler final: IComponentHandler {
    REFCOUNT
    BEGIN_QI GIVE(FUnknown,IComponentHandler) GIVE(IComponentHandler,IComponentHandler) END_QI
    int notices=0;
    tresult PLUGIN_API beginEdit(ParamID)override{return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID,ParamValue)override{return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID)override{return kResultOk;}
    tresult PLUGIN_API restartComponent(int32 flags)override{if(flags&kLatencyChanged)notices++;return kResultOk;}
};
using V=std::vector<float>;
void mono(Processor& p,int sr){
    SpeakerArrangement a=SpeakerArr::kMono;
    check(p.setBusArrangements(&a,1,&a,1)==kResultOk);
    ProcessSetup s{kRealtime,kSample32,512,double(sr)};
    check(p.setupProcessing(s)==kResultOk);
    p.setActive(1);p.setProcessing(1);
}
V render(Processor& p,V& x,int block,bool learn=false,V* reference=nullptr){
    p.setProcessing(0);p.setProcessing(1);
    p.command=learn?1:0;
    const int delay=p.getLatencySamples(),n=x.size();
    V input=x,out(n+delay),r;
    input.resize(out.size());
    if(reference){r=*reference;r.resize(out.size());p.activateBus(kAudio,kInput,1,1);}
    ProcessData d;AudioBusBuffers b[3];
    for(auto& buf:b)buf.numChannels=1;
    d.inputs=b;d.outputs=b+2;d.numInputs=reference?2:1;d.numOutputs=1;d.symbolicSampleSize=kSample32;
    for(int i=0;i<n+delay;i+=block){
        d.numSamples=std::min(block,n+delay-i);
        auto a=input.data()+i,y=out.data()+i,ref=reference?r.data()+i:nullptr;
        b[0].channelBuffers32=&a;b[1].channelBuffers32=&ref;b[2].channelBuffers32=&y;
        check(p.process(d)==kResultOk);
    }
    for(float v:out)check(std::isfinite(v));
    return out;
}
float error(const V& a,const V& b,int delta=0){
    float v=0;for(size_t i=0;i<a.size();i++)v=std::max(v,std::abs(a[i]-b[i+delta]));return v;
}
int main(int argc,char** argv){
    auto z=std::make_unique<Processor>();
    auto& p=*z;Handler h;p.setComponentHandler(&h);
    std::mt19937 rng(77);std::normal_distribution<float> noise(0,.008f);
    V x(120000);for(auto& f:x)f=noise(rng);
    for(int sr:{44100,48000,96000}){
        mono(p,sr);
        for(int m=0;m<4;m++){
            int before=h.notices,old=p.mode();
            p.setParamNormalized(Mode,m/3.);
            check(h.notices==before+(old!=m));
            int d=p.getLatencySamples();
            check(d==latencySamples[m]);
            for(int i=0;i<num;i++)if(i!=Mode)p.param[i]=i==Mix?1:0;
            V y=render(p,x,64);
            float err=error(x,y,d);check(err<1e-6);
            p.param[Bypass]=1;
            y=render(p,x,97);check(error(x,y,d)==0);
            for(int i=0;i<num;i++)if(i!=Mode)p.param[i]=defaults[0][i];
            p.param[NeuralVoice]=1;p.param[Focus]=.2;p.param[DeClick]=.4;
            auto wet=render(p,x,64);
            auto other=render(p,x,173);
            check(error(wet,other)<1.e-6);
            p.param[Listen]=1;
            auto residue=render(p,x,64);
            for(size_t i=0;i<x.size();i++)check(std::abs(wet[i+d]+residue[i+d]-x[i])<1.e-6);
            p.param[Listen]=0;
            std::cout<<sr<<" Hz "<<qualityName[m]<<" measured unity delay "<<d<<" max error "<<err<<" bypass, delta and variable buffers pass"<<std::endl;
        }
        p.setActive(0);
    }
    mono(p,48000);
    for(int m=0;m<4;m++){
        p.setParamNormalized(Mode,m/3.);
        auto a=render(p,x,64,true);
        check(p.status==1&&p.saved.profiles[m].rate==48000);
    }
    p.param[Keyboard]=.47;
    Memory mem;check(p.getState(&mem)==kResultOk);mem.pos=0;
    auto q=std::make_unique<Processor>();check(q->setState(&mem)==kResultOk);mono(*q,48000);
    check(q->mode()==3&&q->param[Keyboard]==.47&&q->param[NeuralVoice]==1);
    Memory legacy;legacy.bytes=mem.bytes;legacy.pos=0;
    for(size_t i=4;i<8;i++)legacy.bytes.at(i)=0;
    check(q->setState(&legacy)==kResultOk&&q->param[NeuralVoice]==0);
    mem.pos=0;check(q->setState(&mem)==kResultOk&&q->param[NeuralVoice]==1);
    std::cout<<"Legacy state flag and Neural voice restore pass"<<std::endl;
    for(int m=0;m<4;m++){
        q->setParamNormalized(Mode,m/3.);
        render(*q,x,64);check(q->status==1);
        check(q->saved.profiles[m].noise==p.saved.profiles[m].noise);
    }
    q->setActive(0);mono(*q,44100);check(q->status==0);
    mem.pos=0;mem.bytes.resize(12);check(q->setState(&mem)!=kResultOk);
    std::cout<<"4 noise profiles, controls, quality, sample rate and corrupt state pass. Host delay notifications: "<<h.notices<<std::endl;
    for(int m=0;m<4;m++){
        for(int i=0;i<num;i++)p.param[i]=0;
        p.setParamNormalized(Mode,m/3.);
        p.param[Mix]=1;p.param[BleedAmount]=1;p.param[GainL]=.75;p.param[Lag]=397./4800;
        V r(x.size());for(size_t i=397;i<r.size();i++)r[i]=.5*x[i-397];
        V silence(x.size());
        auto y=render(p,r,64,false,&x);check(error(silence,y,p.getLatencySamples())<1e-7);
        p.param[Bypass]=1;
        auto dry=render(p,r,64,false,&x);check(error(r,dry,p.getLatencySamples())==0);
    }
    std::cout<<"Sidechain 397-sample cancellation and true dry bypass pass"<<std::endl;
    for(int v:{5,6,7,10,11}){
        Preset f;f.variant=v;f.v[4]=.47;f.v[27]=v==11;
        check(validPreset(f,v<7?120:v==7?168:v==10?224:232));check(f.v[27]==(v==11));check(f.v[v==5?Keyboard:4]==.47);
        check(!validPreset(f,78));
    }
    for(int i=1;i<argc;i++){
        std::ifstream in(argv[i],std::ios::binary);Preset f;
        in.read((char*)&f,sizeof(f));check(validPreset(f,in.gcount()));
        std::cout<<"Read preset "<<i<<" keyboard "<<f.v[Keyboard]<<" quality "<<std::round(f.v[Mode]*3)<<std::endl;
    }
    std::cout<<"Legacy and Prism preset mapping pass"<<std::endl;
    // Real input and output through IAudioProcessor, with an independent expected delay.
    for(int sr:{44100,48000,96000}){
        p.setActive(0);mono(p,sr);
        for(int m=0;m<4;m++){
            p.setParamNormalized(Mode,m/3.);
            p.applyRoute(Route{Route::standard});
            int expected[]={524,2297,4089,13305};
            int d=p.getLatencySamples();check(d==expected[m]);
            for(int j=0;j<num;j++)if(j!=Mode)p.param[j]=j==Mix?1:0;
            V xi(18000);xi[214]=.6f;
            auto yi=render(p,xi,64);check(error(xi,yi,d)<1.e-5);
            for(int j=0;j<num;j++)if(j!=Mode)p.param[j]=defaults[0][j];
            p.param[Focus]=.6;p.param[Ess]=.4;p.param[DeClick]=.3;p.param[NeuralVoice]=1;
            V part(x.begin(),x.begin()+23000);
            auto wet=render(p,part,64);
            check(error(wet,render(p,part,509))<.00001);
            p.param[Listen]=1;auto cut=render(p,part,173);
            for(int i=0;i<int(part.size());i++)check(std::abs(wet[i+d]+cut[i+d]-part[i])<1e-6);
            p.param[Bypass]=1;check(error(part,render(p,part,47),d)==0);
            std::cout<<sr<<" "<<qualityName[m]<<" serial latency "<<d<<" impulse, bypass, difference, 64/509 blocks pass"<<std::endl;
        }
    }
    p.setActive(0);mono(p,48000);
    for(int j=0;j<num;j++)p.param[j]=defaults[0][j];
    p.param[Focus]=.75;p.param[Tail]=.68;p.param[NeuralVoice]=1;
    Route r{Route::flag};r.append(2);r.append(4);r.append(2);
    check(r.size()==2);p.applyRoute(r);check(p.getLatencySamples()==254);
    V burst(32000);for(int i=0;i<(int)burst.size();i++)burst[i]=noise(rng)*(i%1100<140?16.f:.08f);
    auto ab=render(p,burst,64);r.move(1,-1);p.applyRoute(r);auto ba=render(p,burst,64);
    std::cout<<"Desk to Voice vs Voice to Desk max difference "<<error(ab,ba)<<std::endl;
    check(error(ab,ba)>1.e-5);
    r.put(0,12);p.applyRoute(r);check(p.getLatencySamples()==254);
    Memory st;check(p.getState(&st)==kResultOk);st.pos=0;
    check(q->setState(&st)==kResultOk&&q->route().bits==r.bits);
    r.remove(0);p.applyRoute(r);check(p.getLatencySamples()==127);
    r.remove(0);p.applyRoute(r);check(p.getLatencySamples()==0&&error(burst,render(p,burst,64))==0);
    check(!Route{0x100011}.valid()&&!Route{0x100030}.valid()&&!Route{0x100006}.valid());
    Preset bad{};bad.route=0x100022;check(!validPreset(bad,240));
    p.applyRoute(Route{Route::standard});render(p,x,64,true);check(p.status==1);
    p.applyRoute({});check(p.getLatencySamples()==127);
    std::cout<<"Reorder, bypass slot, remove, empty, bad routes, serial learn and project recall pass"<<std::endl;
    p.setComponentHandler(nullptr);return 0;
}
