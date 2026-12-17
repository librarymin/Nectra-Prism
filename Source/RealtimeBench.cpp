// Compile with -I pointing to the Source directory for the version under test.
// The additional CPU clock probes are diagnostic only and are not in the plug-in.
#define main previousChecks
#include <Checks.cpp>
#undef main
#include <ctime>
#include <iomanip>
#include <cstdint>
static double cpuTime(){
    timespec ts{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ts)!=0)std::abort();
    return ts.tv_sec*1e6+ts.tv_nsec/1e3;
}
using Clock=std::chrono::steady_clock;
static double at(std::vector<double>& a,double percentile){
    return a[size_t((a.size()-1)*percentile)];
}
int main(int argc,char** argv){
    check(argc>=5);
    int block=std::atoi(argv[2]),mode=std::atoi(argv[3]),visible=std::atoi(argv[4]),reps=argc>5?std::atoi(argv[5]):4;
    constexpr int N=48000*8;check(block>0&&N%block==0);
    V src(N);std::ifstream f(argv[1],std::ios::binary);f.seekg(44);
    for(float& v:src){short i;check(f.read((char*)&i,2));v=i/32768.f;}
    auto owner=std::make_unique<Processor>();auto& p=*owner;p.setParamNormalized(Mode,mode/3.);mono(p,48000);
    p.monitor.visible=visible!=0;auto delay=p.getLatencySamples();check(delay==latencySamples[mode]);
    AudioBusBuffers buses[2]{};buses[0].numChannels=buses[1].numChannels=1;
    ProcessData d;d.inputs=buses;d.outputs=buses+1;d.numInputs=d.numOutputs=1;
    d.symbolicSampleSize=kSample32;d.numSamples=block;V output(block);
    float* out=output.data();buses[1].channelBuffers32=&out;
    std::vector<double> wall,cpu,learn,learnCpu;
    const auto count=N/block*reps;wall.reserve(count);cpu.reserve(count);
    int wallLate=0,cpuLate=0;double deadline=1e6*block/48000.,maxLateCpu=0;
    uint64_t hash=1469598103934665603ull;
    for(int j=0;j<=reps;j++){
        p.setProcessing(0);p.setProcessing(1);p.command=1;
        for(int i=0;i<N;i+=block){
            float* in=src.data()+i;buses[0].channelBuffers32=&in;
            bool before=p.progress.load()>=0;
            double c=cpuTime();auto t=Clock::now();
            auto code=p.process(d);
            double w=std::chrono::duration<double,std::micro>(Clock::now()-t).count();
            c=cpuTime()-c;
            check(code==kResultOk);
            if(j){
                wall.push_back(w);cpu.push_back(c);
                if(w>deadline){++wallLate;maxLateCpu=std::max(maxLateCpu,c);}
                if(c>deadline)++cpuLate;
                if(before&&p.progress.load()<0){learn.push_back(w);learnCpu.push_back(c);}
            }
            for(float v:output){check(std::isfinite(v));uint32_t b;std::memcpy(&b,&v,4);hash=(hash^b)*1099511628211ull;}
        }
        check(p.status==1);
    }
    check(learn.size()==size_t(reps));for(auto* a:{&wall,&cpu,&learn,&learnCpu})std::sort(a->begin(),a->end());
    std::cout<<std::fixed<<std::setprecision(3)<<block<<","<<mode<<","<<visible<<","<<delay<<","<<wall.size()<<","
        <<at(wall,.5)<<","<<at(wall,.99)<<","<<at(wall,.999)<<","<<wall.back()<<","<<wallLate<<","
        <<at(cpu,.5)<<","<<at(cpu,.99)<<","<<cpu.back()<<","<<cpuLate<<","<<maxLateCpu<<","<<at(learnCpu,.5)<<","<<hash<<std::endl;
}
