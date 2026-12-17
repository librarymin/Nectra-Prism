// Local, offline host for Nectra Prism 1.0.0-RC1 Test Kit RC1. Uses only fixed test data.
// No sound device, no device enumeration, no network, no registry writes.
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <ctime>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <cpuid.h>
#include <bcrypt.h>
#include "KitHashes.h"
#else
#include <dlfcn.h>
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace fs=std::filesystem;
using namespace std;
using Clock=chrono::steady_clock;
using Audio=vector<float>;
using Bytes=vector<unsigned char>;
static fs::path root,folder;
static string stage="start";
static ofstream events;
static void mark(const string& id){stage=id;events<<id<<endl;}
static void check(bool pass,const char* code){if(!pass)throw runtime_error(code);}
static double elapsed(Clock::time_point t){return chrono::duration<double,micro>(Clock::now()-t).count();}
static ofstream writer(string name){
    ofstream f(folder/name,ios::binary);check(f.is_open(),"write_error");
    f.exceptions(ios::badbit|ios::failbit);f<<fixed<<setprecision(4);return f;
}
static Bytes readBytes(const fs::path& path,size_t limit){
    ifstream f(path,ios::binary|ios::ate);
    check(bool(f),"missing_file");auto n=f.tellg();check(n>=0&&uint64_t(n)<=limit,"size_error");
    Bytes data(static_cast<size_t>(n));f.seekg(0);
    if(!data.empty())check(bool(f.read((char*)data.data(),data.size())),"read_error");
    return data;
}
static uint32_t crc(const Bytes& bytes){
    static const auto table=[](){
        array<uint32_t,256> t{};
        for(unsigned i=0;i<256;++i){uint32_t c=i;for(int k=0;k<8;++k)c=(c>>1)^((c&1)?0xedb88320u:0);t[i]=c;}
        return t;
    }();
    uint32_t c=~0u;for(auto b:bytes)c=(c>>8)^table[(c^b)&255];return ~c;
}
static Audio fixture(bool clean=false){
    auto data=readBytes(root/"Samples"/(clean?"Desk-Clean.wav":"Desk.wav"),900000);
    check(data.size()==811826&&crc(data)==(clean?0xa23574cbu:0x2799fdddu),"fixture_mismatch");
    Audio a((data.size()-44)/2);for(size_t i=0;i<a.size();i++){
        int16_t x;memcpy(&x,data.data()+44+i*2,2);a[i]=float(x)/32768.f;
    }
    return a;
}
struct Memory final:IBStream{
    Bytes bytes;size_t pos=0;
    tresult PLUGIN_API queryInterface(const TUID id,void** out)override{
        if(!out)return kInvalidArgument;
        *out=nullptr;
        if(!memcmp(id,IBStream_iid,16)||!memcmp(id,FUnknown_iid,16)){*out=static_cast<IBStream*>(this);return kResultOk;}
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef()override{return 1;}
    uint32 PLUGIN_API release()override{return 1;}
    tresult PLUGIN_API read(void* p,int32 n,int32* done)override{
        if(n<0||!p||pos+size_t(n)>bytes.size())return kResultFalse;
        memcpy(p,bytes.data()+pos,n);pos+=n;if(done)*done=n;return kResultOk;
    }
    tresult PLUGIN_API write(void* p,int32 n,int32* done)override{
        if(n<0||!p||pos+size_t(n)>65536)return kResultFalse;
        if(bytes.size()<pos+n)bytes.resize(pos+n);
        memcpy(bytes.data()+pos,p,n);pos+=n;if(done)*done=n;return kResultOk;
    }
    tresult PLUGIN_API seek(int64,int32,int64*)override{return kNotImplemented;}
    tresult PLUGIN_API tell(int64* n)override{if(!n)return kInvalidArgument;*n=pos;return kResultOk;}
};
constexpr int delay[]={127,702,1278,4350};
struct Host{
#ifdef _WIN32
    HMODULE module{};
#else
    void* module{};
#endif
    bool(*leave)()=nullptr;
    IPluginFactory* factory=nullptr;IComponent* comp=nullptr;IAudioProcessor* dsp=nullptr;IEditController* ctrl=nullptr;
    double defaults[32]{};
    void open(bool old){
        mark(old?"load_0210":"load_rc1");
#ifdef _WIN32
        fs::path lib=root/(old?L"Diagnostics\\Prism0210.dll":L"NectraPrism.vst3\\Contents\\x86_64-win\\NectraPrism.vst3");
        auto bytes=readBytes(lib,1000000);unsigned char hash[32]{};
        check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes.data(),ULONG(bytes.size()),hash,32)==0,"hash_api");
        ostringstream hexes;for(unsigned char b:hash)hexes<<hex<<setfill('0')<<setw(2)<<int(b);
        check(hexes.str()==(old?PRISM_BASE_SHA:PRISM_CURRENT_SHA),"binary_mismatch");
        module=LoadLibraryExW(lib.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module){events<<"win32_error="<<GetLastError()<<endl;throw runtime_error("module_load");}
        auto init=(bool(*)())GetProcAddress(module,"InitDll");
        auto get=(IPluginFactory*(*)())GetProcAddress(module,"GetPluginFactory");
        leave=(bool(*)())GetProcAddress(module,"ExitDll");check(init&&get&&leave&&init(),"module_init");
#else
        module=dlopen((root/"Diagnostics"/(old?"0210.so":"rc1.so")).c_str(),RTLD_NOW|RTLD_LOCAL);
        check(module!=nullptr,"module_load");
        auto init=(bool(*)(void*))dlsym(module,"ModuleEntry");
        auto get=(IPluginFactory*(*)())dlsym(module,"GetPluginFactory");
        leave=(bool(*)())dlsym(module,"ModuleExit");check(init&&get&&leave&&init(module),"module_init");
#endif
        factory=get();PClassInfo info{};
        check(factory&&factory->countClasses()==1&&factory->getClassInfo(0,&info)==kResultOk&&!strcmp(info.name,"Nectra Prism"),"factory");
        check(factory->createInstance(info.cid,IComponent_iid,(void**)&comp)==kResultOk&&comp,"component");
        check(comp->initialize(nullptr)==kResultOk,"initialize");
        check(comp->queryInterface(IAudioProcessor_iid,(void**)&dsp)==kResultOk&&dsp,"processor");
        check(comp->queryInterface(IEditController_iid,(void**)&ctrl)==kResultOk&&ctrl&&ctrl->getParameterCount()==32,"controller");
        for(int i=0;i<32;i++){ParameterInfo p{};check(ctrl->getParameterInfo(i,p)==kResultOk&&p.id==unsigned(i),"parameters");defaults[i]=p.defaultNormalizedValue;}
        mark("loaded");
    }
    void close(){
        mark("unload");dsp->release();ctrl->release();comp->terminate();comp->release();factory->release();
        check(leave(),"module_exit");
#ifdef _WIN32
        check(FreeLibrary(module)!=0,"free_module");
#else
        check(dlclose(module)==0,"free_module");
#endif
    }
    void set(int n,double v){check(ctrl->setParamNormalized(n,v)==kResultOk,"parameter");}
    void configure(int sr,int channels,int bits,int maxBlock,int mode){
        for(int i=0;i<32;i++)set(i,i==26?mode/3.:defaults[i]);
        SpeakerArrangement layout=channels==1?SpeakerArr::kMono:SpeakerArr::kStereo;
        check(dsp->setBusArrangements(&layout,1,&layout,1)==kResultOk,"bus_layout");
        ProcessSetup setup{kRealtime,bits==32?kSample32:kSample64,maxBlock,double(sr)};
        check(dsp->setupProcessing(setup)==kResultOk&&dsp->getLatencySamples()==unsigned(delay[mode]),"latency_report");
        check(comp->setActive(true)==kResultOk,"activate");
    }
    void start(){check(dsp->setProcessing(1)==kResultOk,"start");}
    void stop(){check(dsp->setProcessing(0)==kResultOk,"stop");}
    void finish(){stop();check(comp->setActive(0)==kResultOk,"deactivate");}
};
template<class T>struct Block{
    T input[2][512]{},output[2][512]{};
    T *a[2]={input[0],input[1]},*b[2]={output[0],output[1]};
    AudioBusBuffers bus[2]{};ProcessData d;
    Block(int ch,int n,bool inPlace=false){
        d.numInputs=d.numOutputs=1;d.inputs=bus;d.outputs=bus+1;
        bus[0].numChannels=bus[1].numChannels=ch;d.numSamples=n;
        if constexpr(sizeof(T)==4){
            d.symbolicSampleSize=kSample32;bus[0].channelBuffers32=a;bus[1].channelBuffers32=inPlace?a:b;
        }else{
            d.symbolicSampleSize=kSample64;bus[0].channelBuffers64=a;bus[1].channelBuffers64=inPlace?a:b;
        }
    }
};
static double change(const Audio& a,const Audio& b){
    check(a.size()==b.size(),"length_mismatch");
    double m=0;for(size_t i=0;i<a.size();i++)m=max(m,abs(double(a[i])-b[i]));return m;
}
template<class T>void verify(Host& h,int sr,int ch,int mode,ofstream& f){
    h.configure(sr,ch,sizeof(T)*8,512,mode);
    h.set(0,1);h.start();Block<T> buf(ch,64,true);
    int measured=-1;double err=0;int pattern[]={1,7,8,32,63,64,97,128,255,509};
    for(int pos=0,k=0;pos<delay[mode]+1024;k++){
        int n=pattern[k%10];buf.d.numSamples=n;
        for(int c=0;c<ch;c++)for(int i=0;i<n;i++)buf.a[c][i]=i+pos?0:(c?-.25:.5);
        check(h.dsp->process(buf.d)==kResultOk,"variable_block");
        for(int c=0;c<ch;c++)for(int i=0;i<n;i++){
            double v=buf.a[c][i];check(isfinite(v),"nonfinite_impulse");
            if(!c&&abs(v)>.01&&measured<0)measured=i+pos;
            err=max(err,abs(v-(i+pos==delay[mode]?(c?-.25:.5):0)));
        }
        pos+=n;
    }
    h.finish();f<<sr<<","<<ch<<","<<8*sizeof(T)<<","<<mode<<","<<delay[mode]<<","<<measured<<","<<err<<endl;
    check(measured==delay[mode]&&err<1e-6,"impulse_mismatch");
}
static Audio render(Host& h,const Audio& x,int n,int mode=0){
    h.start();Block<float> b(1,n);Audio y(x.size());int latency=delay[mode];
    for(int i=0;i<int(x.size())+latency;i+=n){
        for(int k=0;k<n;k++)b.a[0][k]=i+k<int(x.size())?x[i+k]:0;
        check(h.dsp->process(b.d)==kResultOk,"fixture_process");
        for(int k=0;k<n;k++){
            int j=i+k-latency;float v=b.b[0][k];check(isfinite(v),"nonfinite_audio");
            if(j>=0&&j<int(x.size()))y[j]=v;
        }
    }
    h.stop();return y;
}
static void accuracy(Host& h){
    auto f=writer("impulses.csv");f<<"hz,channels,precision,mode,reported_samples,measured_samples,max_error\n";
    for(int sr:{44100,48000,96000})for(int ch:{1,2})for(int mode=0;mode<4;mode++){
        mark("impulse_"+to_string(sr)+"_"+to_string(ch)+"_"+to_string(mode));
        verify<float>(h,sr,ch,mode,f);verify<double>(h,sr,ch,mode,f);
    }
    mark("state_roundtrip");auto x=fixture();
    h.configure(48000,1,32,512,0);h.set(20,.77);h.set(21,.68);h.set(31,1);h.set(14,.29);
    Memory state;check(h.comp->getState(&state)==kResultOk&&!state.bytes.empty(),"get_state");
    auto before=render(h,x,64);h.set(20,.01);h.set(21,.03);
    state.pos=0;check(h.comp->setState(&state)==kResultOk,"restore_state");
    auto after=render(h,x,64);
    auto different=render(h,x,257);
    h.set(1,1);auto residue=render(h,x,64);
    double sumError=0;for(size_t i=0;i<x.size();i++)sumError=max(sumError,abs(double(after[i])+residue[i]-x[i]));
    auto stats=writer("correctness.csv");
    stats<<"state_bytes,state_diff,block_diff,wet_plus_removed_diff\n"<<scientific<<setprecision(8)<<state.bytes.size()<<","<<change(before,after)<<","<<change(after,different)<<","<<sumError<<endl;
    check(change(before,after)<1.e-6&&change(after,different)<1.e-6&&sumError<1.e-6,"state_or_residue");
    check(h.comp->setActive(false)==kResultOk,"deactivate");
}
static double db(double power){return 10*log10(max(1.e-20,power));}
static void segmentStats(const string& label,const Audio& x,const Audio& clean,const Audio& y){
    auto f=writer(label+"_segments.csv");f<<"start_frame,frames,input_rms_dbfs,clean_rms_dbfs,output_rms_dbfs,removed_rms_dbfs,input_error_db,output_error_db,error_reduction_db,peak_dbfs\n";
    for(size_t i=0;i<x.size();i+=4800){
        auto last=min(x.size(),i+4800);double xx=0,cc=0,yy=0,dd=0,e0=0,e1=0,peak=0;
        for(size_t j=i;j<last;j++){
            double a=x[j],b=clean[j],z=y[j];xx+=a*a;cc+=b*b;yy+=z*z;
            dd+=(a-z)*(a-z);e0+=(a-b)*(a-b);e1+=(z-b)*(z-b);peak=max(peak,z*z);
        }
        double n=last-i;
        f<<i<<","<<n<<","<<db(xx/n)<<","<<db(cc/n)<<","<<db(yy/n)<<","<<db(dd/n)<<","<<db(e0/n)<<","<<db(e1/n)<<","<<db(e0/n)-db(e1/n)<<","<<db(peak)<<"\n";
    }
}
struct Timer{
#ifdef _WIN32
    HANDLE timer=nullptr;
    void enable(){
        timer=CreateWaitableTimerExW(nullptr,nullptr,2,TIMER_MODIFY_STATE|SYNCHRONIZE);
        if(!timer){timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);mark("normal_timer");}
        else mark("high_resolution_timer");
        check(timer,"timer_init");
    }
    ~Timer(){if(timer)CloseHandle(timer);}
    void until(Clock::time_point at){
        auto left=chrono::duration_cast<chrono::nanoseconds>(at-Clock::now()).count();
        if(left>0){
            LARGE_INTEGER due;due.QuadPart=-max<long long>(1,left/100);
            check(SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)&&WaitForSingleObject(timer,3000)==WAIT_OBJECT_0,"timer_wait");
        }
    }
#else
    void enable(){}
    void until(Clock::time_point at){this_thread::sleep_until(at);}
#endif
};
struct Bench{
    ofstream table,trace;
    explicit Bench(const string& tag):table(writer(tag+"_timing.csv")),trace(writer(tag+"_trace.csv")){
        table<<"case,hz,channels,mode,block,reported_delay,calls,budget_us,mean_us,p50_us,p95_us,p99_us,p999_us,max_us,over_budget,over_half_budget,longest_over_run,wake_p99_us,start_to_finish_late,peak,output_hash\n";
        trace<<"case,call,process_us,wake_late_us\n";
    }
    void run(Host& h,const Audio& x,string id,int sr,int channels,int mode,int n,int calls,bool paced=false,bool full=false){
        mark(id);
        h.configure(sr,channels,32,n,mode);h.start();
        Block<float> b(channels,n);Timer timer;
        if(paced)timer.enable();
        vector<double> times(calls),wake(calls);
        double budget=1.e6*n/sr,peak=0,total=0;
        int late=0,overHalf=0,completeLate=0,run=0,streak=0;
        uint64_t hash=1469598103934665603ull;
        int warm=sr/n;int cursor=0;Clock::time_point origin{};
        for(int i=-warm;i<calls;i++){
            if(i==0){h.stop();h.start();cursor=0;}
            for(int k=0;k<n;k++){
                float value=x[cursor++];if(cursor==384000)cursor=0;
                b.a[0][k]=value;if(channels==2)b.a[1][k]=-.5f*value;
            }
            Clock::time_point due{};
            if(paced&&i>=0){
                if(i==0)origin=Clock::now()+chrono::milliseconds(2);
                due=origin+chrono::duration_cast<Clock::duration>(chrono::nanoseconds(1000000000LL*n*i/sr));
                timer.until(due);
            }
            auto start=Clock::now();
            tresult ok=h.dsp->process(b.d);
            double us=elapsed(start);
            check(ok==kResultOk,"audio_process");
            if(i<0)continue;
            if(paced)wake[i]=max(0.,chrono::duration<double,micro>(start-due).count());
            times[i]=us;total+=us;
            if(us>budget){late++;streak=max(streak,++run);}else run=0;
            if(us>budget*.5)overHalf++;
            if(paced&&us+wake[i]>budget)completeLate++;
            for(int ch=0;ch<channels;ch++)for(int k=0;k<n;k++){
                float v=b.b[ch][k];check(isfinite(v),"nonfinite_benchmark");peak=max(peak,abs(double(v)));
                uint32_t bits;memcpy(&bits,&v,4);hash=(hash^bits)*1099511628211ull;
            }
        }
        h.finish();check(peak>1.e-6,"silent_output");
        // Delay all file operations until after the measured loop.
        for(int i=0;i<calls;i++)if(full||paced||times[i]>.5*budget||i%256==0)
            trace<<id<<","<<i<<","<<times[i]<<","<<wake[i]<<"\n";
        trace.flush();
        sort(times.begin(),times.end());sort(wake.begin(),wake.end());
        auto q=[&](double p){return times[size_t(p*(calls-1))];};
        table<<id<<","<<sr<<","<<channels<<","<<mode<<","<<n<<","<<delay[mode]<<","<<calls<<","<<budget<<","<<total/calls
             <<","<<q(.5)<<","<<q(.95)<<","<<q(.99)<<","<<q(.999)<<","<<times.back()<<","<<late<<","<<overHalf<<","<<streak
             <<","<<wake[size_t(.99*(calls-1))]<<","<<completeLate<<","<<peak<<","<<hex<<hash<<dec<<endl;
    }
};
static void extended(Host& h,const Audio& x,string tag){
    Bench b(tag);
    for(int n:{8,16,32,64,128,256})b.run(h,x,"buffer_"+to_string(n),48000,1,0,n,768000/n);
    for(int rate:{44100,48000,96000})for(int channels:{1,2})
        b.run(h,x,"rate_"+to_string(rate)+"_ch"+to_string(channels),rate,channels,0,64,6000);
    for(int mode:{1,2,3})b.run(h,x,"quality_"+to_string(mode),48000,1,mode,64,6000);
    h.configure(48000,1,32,64,0);
    auto y=render(h,x,64);segmentStats(tag,x,fixture(true),y);
    check(h.comp->setActive(false)==kResultOk,"end_segments");
}
#ifdef _WIN32
static void resources(ostream& f,int i){
    DWORD count=0;GetProcessHandleCount(GetCurrentProcess(),&count);
    PROCESS_MEMORY_COUNTERS_EX mem{};mem.cb=sizeof(mem);
    bool valid=GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&mem,sizeof mem);
    f<<i<<","<<count<<","<<GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<<","<<GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)<<","
     <<(valid?mem.WorkingSetSize:0)<<","<<(valid?mem.PrivateUsage:0)<<endl;
}
static void gui(Host& h,const string& tag){
    auto x=fixture(),clean=fixture(true);
    h.configure(48000,1,32,64,0);
    HWND parent=CreateWindowExW(0,L"STATIC",L"PrismTest",WS_POPUP,0,0,2000,1500,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(parent,"hidden_parent");
    auto mem=writer(tag+"_memory.csv");mem<<"iteration,handles,gdi,user,working_bytes,private_bytes\n";
    auto log=writer(tag+"_resize.csv");log<<"iteration,width,height,resize_and_first_paint_us,settled_paint_us,settled_was_measured\n";
    auto launch=writer(tag+"_launch.csv");launch<<"iteration,create_attach_paint_us,refresh_paint_us\n";
    resources(mem,0);
    for(int i=1;i<=40;i++){
        mark("window_"+to_string(i));
        auto opened=Clock::now();auto view=h.ctrl->createView(ViewType::kEditor);
        check(view&&view->attached(parent,kPlatformTypeHWND)==kResultOk&&view->canResize()==kResultTrue,"attach");
        HWND child=GetWindow(parent,GW_CHILD);check(child!=nullptr,"missing_child");
        auto paint=[&](){InvalidateRect(child,nullptr,FALSE);SendMessageW(child,WM_PAINT,0,0);GdiFlush();};
        paint();double first=elapsed(opened);
        auto refresh=Clock::now();SendMessageW(child,WM_TIMER,1,0);paint();
        launch<<i<<","<<first<<","<<elapsed(refresh)<<endl;
        auto press=[&](int x,int y){
            SendMessageW(child,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
            SendMessageW(child,WM_LBUTTONUP,0,MAKELPARAM(x,y));paint();
        };
        if(i==1){
            paint();press(500,30);check(h.ctrl->getParamNormalized(0)>.5,"ui_bypass");
            press(605,30);check(h.ctrl->getParamNormalized(0)<.5,"ui_processed");
            press(100,311);mark("learn_2s");
            auto y=render(h,x,64);Memory saved;check(h.comp->getState(&saved)==kResultOk&&saved.bytes.size()>=260,"ui_state");
            uint32_t profileHz=0;memcpy(&profileHz,saved.bytes.data()+256,4);
            events<<"profile_hz="<<profileHz<<endl;
            check(profileHz==48000,"ui_learn");
            segmentStats(tag+"_learned",x,clean,y);
            SendMessageW(child,WM_TIMER,1,0);paint();
            for(int tab=0;tab<7;tab++)press(61+127*tab,356);
            press(865,30);press(865,30);
        }
        for(int width:{736,920,1380,1840}){
            auto start=Clock::now();
            ViewRect want(0,0,width,694*width/920),got;
            check(view->checkSizeConstraint(&want)==kResultOk&&view->onSize(&want)==kResultOk,"resize");
            check(view->getSize(&got)==kResultOk&&got.getWidth()==width&&got.getHeight()==want.getHeight(),"read_size");
            paint();double cost=elapsed(start);
            // Inspect both rapid resizing and the full-detail redraw. Exclude
            // deliberate idle time from the cost of the settled refresh.
            bool settle=i<=3||width==1840;double finalCost=0;
            if(settle){
                Sleep(180);
                auto when=Clock::now();SendMessageW(child,WM_TIMER,1,0);paint();
                finalCost=elapsed(when);
            }
            log<<i<<","<<width<<","<<got.getHeight()<<","<<cost<<","<<finalCost<<","<<int(settle)<<endl;
        }
        check(view->removed()==kResultOk,"detach");view->release();
        check(!GetWindow(parent,GW_CHILD),"child_retained");resources(mem,i);
    }
    DestroyWindow(parent);check(h.comp->setActive(false)==kResultOk,"ui_deactivate");
}
#endif
static const vector<string> jobs={"basic","a1_0210","b1_rc1","b2_rc1","a2_0210","a3_0210","b3_rc1","b4_rc1","a4_0210","matrix_rc1","matrix_0210","paced_rc1","ui_0210","ui_rc1"};
static int worker(int k){
    const string tag=jobs.at(k);
    try{
        events.open(folder/(tag+"_events.txt"),ios::binary);
        check(events.good(),"events_write");Host h;
        h.open(tag.size()>=5&&tag.substr(tag.size()-5)=="_0210");
        if(tag=="basic")accuracy(h);
        else if(tag.find("ui_")==0){
#ifdef _WIN32
            gui(h,tag);
#else
            mark("SKIP_not_windows");
#endif
        }else if(tag=="paced_rc1"){
            Bench bench(tag);auto x=fixture();
            bench.run(h,x,"paced_64",48000,1,0,64,9000,true);
            bench.run(h,x,"paced_128",48000,1,0,128,4500,true);
        }else if(tag.find("matrix")==0)extended(h,fixture(),tag);
        else{
            Bench bench(tag);auto x=fixture();
            bench.run(h,x,"main_64",48000,1,0,64,24000,false,true);
            bench.run(h,x,"stereo96_64",96000,2,0,64,12000,false,true);
        }
        h.close();mark("PASS");events.close();
        return 0;
    }catch(const exception& e){
        events<<"FAIL "<<stage;
        if(dynamic_cast<const runtime_error*>(&e)&&!dynamic_cast<const system_error*>(&e))events<<" "<<e.what();
        events<<endl;events.close();return 2;
    }catch(...){events<<"FAIL "<<stage<<endl;events.close();return 3;}
}
// Store-only ZIP: no shell, external archiver, or recursive directory enumeration.
static vector<string> allowed(){
    vector<string> names={"summary.txt","system.txt","jobs.csv","impulses.csv","correctness.csv"};
    for(string name:jobs){
        names.push_back(name+"_events.txt");
        if(name=="basic")continue;
        if(name.find("ui_")==0){
            for(auto suffix:{"_resize.csv","_launch.csv","_memory.csv","_learned_segments.csv"})names.push_back(name+suffix);
            continue;
        }
        names.push_back(name+"_timing.csv");names.push_back(name+"_trace.csv");
        if(name.find("matrix")==0)names.push_back(name+"_segments.csv");
    }
    return names;
}
static void archive(const fs::path& target){
    struct Item{string name;uint32_t pos,length,checksum;};
    vector<Item> items;
    fs::path tmp=target;tmp+=".partial";
    ofstream z(tmp,ios::binary);check(z.is_open(),"zip_open");z.exceptions(ios::badbit|ios::failbit);
    auto u16=[&](unsigned v){z.put(char(v&255));z.put(char((v>>8)&255));};
    auto u32=[&](unsigned v){u16(v);u16(v>>16);};
    auto header=[&](const Item& a){
        u16(20);u16(0);u16(0);u16(0);u16(33);u32(a.checksum);u32(a.length);u32(a.length);u16(a.name.size());u16(0);
    };
    for(const auto& name:allowed()){
        auto p=folder/name;
        if(!fs::is_regular_file(p)||fs::is_symlink(p))continue;
        auto data=readBytes(p,4000000);
        Item item{name,uint32_t(z.tellp()),uint32_t(data.size()),crc(data)};
        u32(0x04034b50);header(item);z<<name;if(!data.empty())z.write((const char*)data.data(),data.size());
        items.push_back(item);
    }
    uint32_t base=uint32_t(z.tellp());
    for(auto& a:items){
        u32(0x02014b50);u16(20);header(a);u16(0);u16(0);u16(0);u32(0);u32(a.pos);z<<a.name;
    }
    uint32_t len=uint32_t(z.tellp())-base;
    u32(0x06054b50);u16(0);u16(0);u16(items.size());u16(items.size());u32(len);u32(base);u16(0);z.close();
    auto data=readBytes(tmp,60000000);
    for(auto& a:items){
        auto at=a.pos+30+a.name.size();
        check(at+a.length<=data.size()&&crc(Bytes(data.begin()+at,data.begin()+at+a.length))==a.checksum,"zip_readback");
    }
    fs::rename(tmp,target);
}
static void systemInfo(){
    auto f=writer("system.txt");
    f<<"kit=Prism-1.0.0-RC1-testRC1\nfixture=Desk.wav (bundled speech and simulated transients)\n";
#ifdef _WIN32
    f<<"platform=Windows x64\n";
    using RtlVersion=LONG(WINAPI*)(OSVERSIONINFOW*);
    auto version=(RtlVersion)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion");
    OSVERSIONINFOW os{};os.dwOSVersionInfoSize=sizeof(os);
    if(version&&version(&os)==0)f<<"os_build="<<os.dwBuildNumber<<"\n";
    SYSTEM_INFO si{};GetNativeSystemInfo(&si);f<<"logical_processors="<<si.dwNumberOfProcessors<<"\n";
    MEMORYSTATUSEX mem{};mem.dwLength=sizeof(mem);
    if(GlobalMemoryStatusEx(&mem))f<<"physical_memory_GiB_rounded="<<llround(mem.ullTotalPhys/1073741824.)<<"\n";
    unsigned a,b,c,d;
    if(__get_cpuid_max(0x80000000,nullptr)>=0x80000004){
        char model[49]{};
        for(unsigned j=0;j<3;j++){
            __cpuid(0x80000002+j,a,b,c,d);unsigned q[]={a,b,c,d};memcpy(model+j*16,q,16);
        }
        for(char& v:model)if(v&&(v<32||v>126))v='?';
        f<<"cpu_model="<<model<<"\n";
    }
    bool avx=false;
    if(__get_cpuid(1,&a,&b,&c,&d)&&(c&bit_AVX)&&(c&bit_OSXSAVE)){
        unsigned lo,hi;__asm__ volatile("xgetbv":"=a"(lo),"=d"(hi):"c"(0));avx=(lo&6)==6;
    }
    f<<"os_and_cpu_avx="<<avx<<"\n";
    LARGE_INTEGER q{};if(QueryPerformanceFrequency(&q))f<<"counter_hz="<<q.QuadPart<<"\n";
#else
    f<<"platform=Linux validation only\n";
#endif
}
static vector<string> split(const string& s){
    vector<string> v;istringstream in(s);string item;
    while(getline(in,item,','))v.push_back(item);
    return v;
}
static void summarize(int failed){
    auto f=writer("summary.txt");
    f<<"Prism Test Kit RC1   |   0.21.0 + 1.0.0-RC1\n";
    f<<"failed_or_interrupted_jobs="<<failed<<"\n";
    f<<"Audio device access = none. No ASIO or host dropouts are measured.\n";
    f<<"Times are microseconds. Full timing rows and event logs are separate.\n";
    f<<"Output hashes may differ when automatic background estimation engages. UI runs 0.21.0 first.\n";
    for(int channelTest=0;channelTest<2;channelTest++){
    string hash;bool same=true;int valid=0;
    for(string version:{"0210","rc1"}){
        vector<double> median,p99;int over=0,total=0;double peak=0;
        for(int j=1;j<=8;j++){
            auto& tag=jobs[j];if(tag.substr(3)!=version)continue;
            ifstream in(folder/(tag+"_timing.csv"));string row;
            if(!getline(in,row)||!getline(in,row))continue;
            if(channelTest&&!getline(in,row))continue;
            auto v=split(row);if(v.size()!=21)continue;
            try{
                auto count=stoi(v[6]);double m=stod(v[9]),tail=stod(v[11]),mx=stod(v[13]);int n=stoi(v[14]);
                total+=count;median.push_back(m);p99.push_back(tail);peak=max(peak,mx);over+=n;
                if(hash.empty())hash=v.back();
                same=same&&v.back()==hash;valid++;
            }catch(...){continue;}
        }
        if(median.empty())continue;
        auto mid=[](vector<double> a){sort(a.begin(),a.end());return (a[a.size()/2]+a[(a.size()-1)/2])*.5;};
        f<<(version=="0210"?"0.21.0":"1.0.0-RC1")<<(channelTest?" 96k/64 stereo, calls=":" 48k/64 mono, calls=")<<total<<" p50="<<mid(median)<<" p99="<<mid(p99)<<" max="<<peak<<" over="<<over<<"\n";
    }
    f<<(channelTest?"stereo96_comparison_hash_match=":"main_comparison_hash_match=")<<(valid==8?(same?"yes":"no"):"incomplete")<<"\n";
    }
    f<<"Main values summarize the median of the per-pass percentiles. Worst max and total over-budget count shown.\n";
    f<<"Quality 0/1/2/3 = Monitor/Balanced/HQ/Ultra. Main and matrix have no learned room profile.\n";
    f<<"Paced run uses a software timer. wake_late_us includes scheduling and host work. This is not audio device latency.\n";
}
#ifdef _WIN32
static fs::path exePath(){
    vector<wchar_t> path(32768);DWORD n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    check(n>0&&n<path.size(),"exe_path");return fs::path(wstring(path.data(),n));
}
static unsigned long runChild(int k,const string& token){
    auto exe=exePath();
    wstring command=L"\""+exe.wstring()+L"\" --worker "+wstring(token.begin(),token.end())+L" "+to_wstring(k);
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION info{};
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&info))return GetLastError();
    CloseHandle(info.hThread);
    DWORD wait=WaitForSingleObject(info.hProcess,120000),code=0;
    if(wait==WAIT_TIMEOUT){
        // Own test worker only. Keep its partial event file for analysis.
        TerminateProcess(info.hProcess,1460);WaitForSingleObject(info.hProcess,5000);code=1460;
    }else if(wait!=WAIT_OBJECT_0||!GetExitCodeProcess(info.hProcess,&code))code=0xfffffffeu;
    CloseHandle(info.hProcess);return code;
}
#endif
static int parentRun(){
    auto now=time(nullptr);tm local{};
#ifdef _WIN32
    localtime_s(&local,&now);
#else
    localtime_r(&now,&local);
#endif
    char stamp[40]{};strftime(stamp,sizeof stamp,"%Y%m%d-%H%M%S",&local);
    string token;fs::path target;bool made=false;
    for(int k=0;k<100;k++){
        token=string(stamp)+"-"+to_string(k);
        target=root/("Prism-Report-"+token+".zip");folder=root/"Diagnostics"/("log-"+token);
        if(!fs::exists(target)&&fs::create_directory(folder)){made=true;break;}
    }
    check(made,"create_directory");
    systemInfo();
    auto runs=writer("jobs.csv");runs<<"test,exit_code,total_ms\n";
    cout<<"Nectra Prism 1.0.0-RC1   |   PC Test Kit RC1\n"
        <<"마이크와 오디오 장치를 사용하지 않습니다. 결과는 이 폴더에만 저장합니다.\n"
        <<"창을 닫지 마세요. 12번은 약 24초, 13·14번은 각각 10초 이상 걸립니다.\n\n";
    int failed=0;
    for(int j=0;j<int(jobs.size());j++){
        cout<<"["<<j+1<<"/"<<jobs.size()<<"] "<<jobs[j]<<" ... "<<flush;
        auto start=Clock::now();
#ifdef _WIN32
        unsigned long rc=runChild(j,token);
#else
        unsigned long rc=worker(j);
#endif
        double ms=elapsed(start)/1000.;
        runs<<jobs[j]<<","<<rc<<","<<ms<<endl;
        if(rc)failed++;
        cout<<(rc?"CHECK":"OK")<<"  ("<<int(ms)<<" ms)"<<endl;
    }
    runs.close();summarize(failed);archive(target);
    ifstream report(folder/"summary.txt");cout<<"\n"<<report.rdbuf()<<endl;
    cout<<"검사 종료  /  확인이 필요한 단계 "<<failed<<"개\n"
        <<"오류가 있어도 아래 결과 ZIP을 채팅에 첨부해 주세요.\n\n"<<target.filename().string()<<endl;
    return failed?1:0;
}
int main(int argc,char** argv){
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    SetConsoleOutputCP(CP_UTF8);
#endif
    int rc=5;
    try{
#ifdef _WIN32
        root=exePath().parent_path();
#else
        root=fs::current_path();
#endif
        if(argc==4&&string(argv[1])=="--worker"){
            string token=argv[2];int k=stoi(argv[3]);
            check(k>=0&&k<int(jobs.size())&&token.size()<=22&&token.find_first_not_of("0123456789-")==string::npos,"job");
            folder=root/"Diagnostics"/("log-"+token);
            check(fs::is_directory(folder),"job_path");return worker(k);
        }
        check(argc==1,"arguments");
        rc=parentRun();
    }catch(...){
        cerr<<"검사 결과를 저장하지 못했습니다. ZIP을 짧고 쓰기 가능한 경로에 모두 풀었는지 확인하세요.\n"
            <<"Extract all files into a writable folder, then run PrismTest.exe again.\n";
    }
#ifdef _WIN32
    if(argc==1){cout<<"\nEnter 키를 누르면 닫힙니다."<<endl;cin.get();}
#endif
    return rc;
}
