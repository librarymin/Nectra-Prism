// Build with an explicit include path to the version being tested.
#define main earlierTests
#include <Checks.cpp>
#undef main
int main(){
    const int n=48000*8;
    auto host=std::make_unique<Processor>();auto& p=*host;
    mono(p,48000);check(p.getLatencySamples()==127);
    V source(n);check(std::fread(source.data(),4,n,stdin)==size_t(n));
    AudioBusBuffers buses[2];buses[0].numChannels=buses[1].numChannels=1;
    ProcessData d;d.inputs=buses;d.outputs=buses+1;d.numInputs=d.numOutputs=1;
    d.symbolicSampleSize=kSample32;d.numSamples=64;
    float y[64];float* out=y;buses[1].channelBuffers32=&out;
    using Clock=std::chrono::steady_clock;
    std::vector<double> us;us.reserve(n/64*4);double sum=0;
    for(int run=0;run<5;run++){
        p.setProcessing(0);p.setProcessing(1);p.command=1;
        for(int i=0;i<n;i+=64){
            float* in=source.data()+i;buses[0].channelBuffers32=&in;
            auto start=Clock::now();
            auto success=p.process(d);
            double t=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
            check(success==kResultOk);sum+=out[0]*out[0];
            if(run>0)us.push_back(t);
        }
    }
    check(sum>0&&p.status==1);std::sort(us.begin(),us.end());
    std::cout<<"48k/64, mono, Discord, 127 samples, after one warm-up, "<<us.size()<<" calls. us per block: median "<<us[us.size()/2]<<", p99 "<<us[us.size()*99/100]<<", max "<<us.back()<<", over 1333.33us "<<std::count_if(us.begin(),us.end(),[](double x){return x>1333.333;})<<"\n";
}
