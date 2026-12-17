#define main otherChecks
#include "Checks.cpp"
#undef main
#include <thread>
#include <limits>
#include <condition_variable>
#ifndef WITHOUT_ALLOC_HOOKS
// Count ordinary C++ heap operations on this test's render thread only.
thread_local unsigned long long created=0,destroyed=0;
void* operator new(std::size_t n){
    if(void* p=std::malloc(n?n:1)){++created;return p;}
    throw std::bad_alloc();
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p){++destroyed;std::free(p);}}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
#endif
static void processClean(Processor& p,ProcessData& d){
#ifndef WITHOUT_ALLOC_HOOKS
    auto a=created,b=destroyed;
#endif
    check(p.process(d)==kResultOk);
#ifndef WITHOUT_ALLOC_HOOKS
    check(a==created&&b==destroyed);
#endif
}
template<class T> void stream(){
    auto owner=std::make_unique<Processor>();auto& p=*owner;
    constexpr int precision=sizeof(T)==4?kSample32:kSample64;
    ProcessSetup setup{kRealtime,precision,512,48000};
    check(p.setupProcessing(setup)==kResultOk);
    check(p.setActive(true)==kResultOk);p.setProcessing(true);
    ProcessData d;AudioBusBuffers bus[3]{};
    d.inputs=bus;d.outputs=bus+2;d.numInputs=2;d.numOutputs=1;d.symbolicSampleSize=precision;
    T main[2][514]{},out[2][514]{},ref[2][514]{};
    T* a[]={main[0]+1,main[1]+1},*b[]={out[0]+1,out[1]+1},*r[]={ref[0]+1,ref[1]+1};
    for(auto& u:bus)u.numChannels=2;
    auto bind=[&](int i,T** ptr){
        if constexpr(sizeof(T)==4)bus[i].channelBuffers32=ptr;
        else bus[i].channelBuffers64=ptr;
    };
    bind(0,a);bind(1,r);bind(2,b);
    d.numSamples=0;processClean(p,d);
    d.numSamples=64;d.symbolicSampleSize=9;check(p.process(d)==kResultFalse);d.symbolicSampleSize=precision;
    bind(0,nullptr);check(p.process(d)==kResultFalse);bind(0,a);
    b[1]=nullptr;check(p.process(d)==kResultFalse);b[1]=out[1]+1;
    d.numSamples=-1;check(p.process(d)==kResultFalse);
    d.numSamples=64;
    // Keep the previous audio configuration while a state copy owns the gate.
    processClean(p,d);auto before=p.current;
    p.stateLock.lock();p.param[Keyboard]=.127;p.layout=Route::standard;p.param[Mode]=1;
    processClean(p,d);check(!p.running.bits&&p.activeMode==0&&p.current==before);
    p.stateLock.unlock();processClean(p,d);
    check(p.running.bits==Route::standard&&p.activeMode==3&&p.current[Keyboard]==.127f);
    p.monitor.visible=true;p.linked=true;
    int sizes[]={1,8,17,31,32,63,64,97,128,257,509,512};
    std::mt19937 noise(9901);
    for(int i=0;i<2400;i++){
        if(i%120==0)p.setParamNormalized(Mode,(i/120%4)/3.);
        if(i%200==0)p.applyRoute({i%400?Route::standard:0});
        if(i%80==0){p.command=i%160?1:2;p.capture.start();}
        if(i%80==42)p.capture.cancel();
        if(i%123==0){p.setProcessing(0);p.setProcessing(1);}
        for(int n:{Bypass,Listen,AutoHum,Adaptive,NeuralVoice})p.param[n]=(i/31+n)%2;
        for(int n:{Mix,Background,Protect,Mouse,Keyboard,Focus,DeClick,Crackle,ClipFix,Mouth,Pop,BleedAmount,Lag,GainL,GainR})
            p.param[n]=(noise()%1001)*.001;
        int count=sizes[i%12];d.numSamples=count;
        auto target=i%2?b:a;bind(2,target);bus[0].silenceFlags=i%4;bus[1].silenceFlags=(i/7)%4;
        for(int ch=0;ch<2;ch++){
            for(int j=0;j<count;j++){
                a[ch][j]=(int(noise()%10001)-5000)*.0001;
                r[ch][j]=a[ch][j]*.2;
            }
            if(i%7==0)a[ch][0]=std::numeric_limits<T>::quiet_NaN();
            if(i%9==0)r[ch][0]=std::numeric_limits<T>::infinity();
            if(i%11==0)a[ch][0]=std::numeric_limits<T>::max();
            target[ch][-1]=target[ch][count]=T(12345);
        }
        processClean(p,d);
        for(int ch=0;ch<2;ch++){
            check(target[ch][-1]==12345&&target[ch][count]==12345);
            for(int j=0;j<count;j++)check(std::isfinite(target[ch][j]));
        }
    }
    p.setProcessing(0);p.setActive(0);check(p.process(d)==kResultFalse);
    std::cout<<8*sizeof(T)<<"-bit, 2400 stereo blocks, 1..512 frames, aliasing, reference, nonfinite input, restart, mixed routes, guard samples, malformed blocks and forced gate contention PASS\n";
}
template<int M> void calibration(){
    using DSP=ProcessorDSP<M>;using Band=typename DSP::Band;
    typename DSP::Calibration cal;
    std::mt19937 g(1201);cal.period=3;cal.learn();
    std::array<Band,20> history{};
    for(int t=0;t<20;t++){
        for(int j=0;j<3;j++){
            Band a{};
            for(int k=0;k<DSP::B;k++){a[k]=(g()%300)*.0002f;history[t][k]+=a[k];}
            cal.update(a,true,false);
        }
        if(t<19)check(cal.learning&&cal.result==0);
    }
    for(int k=0;k<DSP::B;k++){
        float v[20]{},u=0;for(int j=0;j<20;j++)v[j]=history[j][k];
        std::sort(v,v+20);for(int j=2;j<15;j++)u+=v[j]/(13.f*3);
        check(u==cal.learned[k]);
    }
    auto saved=cal.learned;cal.learn();
    for(int i=0;i<60;i++)cal.update({},false,false);
    check(cal.result==-1&&saved==cal.learned);
    cal.learn();for(int i=0;i<37;i++)cal.update({},false,false);
    Band fixed{};fixed.fill(.5f);cal.learn();for(int i=0;i<60;i++)cal.update(fixed,true,true);
    check(cal.result==1&&std::abs(cal.learned[0]-.5f)<.00001f);
}
void race(){
    auto owner=std::make_unique<Processor>();auto& p=*owner;mono(p,48000);
    Memory file;check(p.getState(&file)==kResultOk);
    Memory other;other.bytes=file.bytes;State alternate;std::memcpy(&alternate,other.bytes.data(),sizeof alternate);
    alternate.control[Keyboard]=.24;alternate.control[Mouse]=.15;
    std::memcpy(other.bytes.data(),&alternate,sizeof alternate);
    std::atomic<int> turns{0},processed{0};std::atomic<bool> ready{false};
    std::thread transfer([&]{
        ready=true;
        for(int i=0;i<400;i++){
            while(processed.load()<i*4+1)std::this_thread::yield();
            auto& src=(i%2)?file:other;src.pos=0;
            check(p.setState(&src)==kResultOk);
            Memory copy;check(p.getState(&copy)==kResultOk&&copy.bytes==src.bytes);
            turns++;
        }
    });
    while(!ready)std::this_thread::yield();
    ProcessData d;AudioBusBuffers b{};float v[64]{},*data=v;
    d.inputs=d.outputs=&b;d.numSamples=64;d.numInputs=d.numOutputs=1;d.symbolicSampleSize=kSample32;
    b.numChannels=1;b.channelBuffers32=&data;
    while(processed<1800||turns<400){
        std::fill_n(v,64,.001f);processClean(p,d);
        for(float x:v)check(std::isfinite(x));
        check((p.current[Keyboard]==defaults[0][Keyboard]&&p.current[Mouse]==defaults[0][Mouse])||
              (p.current[Keyboard]==.24f&&p.current[Mouse]==.15f));
        ++processed;
    }
    transfer.join();std::cout<<"400 concurrent state round trips during "<<processed<<" callbacks, consistent control pairs PASS\n";
}
int main(){
    calibration<0>();calibration<1>();calibration<2>();calibration<3>();
    std::cout<<"Incremental vs conventional noise calibration, all bins in four modes, silence rejection, restart PASS\n";
    stream<float>();stream<double>();race();
#ifndef WITHOUT_ALLOC_HOOKS
    std::cout<<"No ordinary new/delete calls on the measured audio callback thread PASS\n";
    auto a=created,b=destroyed;
    for(int i=0;i<20;i++){auto p=std::make_unique<Processor>();mono(*p,48000);p->setProcessing(0);p->setActive(0);}
    check(created-a==destroyed-b);
    std::cout<<"20 DSP creation/destruction cycles balanced C++ allocation counts PASS\n";
#endif
    std::cout<<"Desk AVX path "<<(prism_cpu::wide()?"enabled":"disabled")<<"\nPASS\n";
}
