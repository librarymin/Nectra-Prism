// Accelerated audio timeline, continuous DSP history. This does not emulate an ASIO driver.
#define main earlierChecks
#include "Checks.cpp"
#undef main
int main(int argc,char** argv){
    check(argc==2);
    constexpr int rate=48000,block=64,loops=225,n=8*rate;
    auto p=std::make_unique<Processor>();mono(*p,rate);
    std::ifstream f(argv[1],std::ios::binary);f.seekg(44);
    V x(n);
    for(auto& a:x){short z=0;check(f.read((char*)&z,2));a=z/32768.f;}
    ProcessData d;AudioBusBuffers buses[2]{};
    buses[0].numChannels=buses[1].numChannels=1;
    float samples[block],*out=samples;buses[1].channelBuffers32=&out;
    d.inputs=buses;d.outputs=buses+1;d.numSamples=block;d.numInputs=d.numOutputs=1;d.symbolicSampleSize=kSample32;
    int calls=0,scans=0;double minEnergy=1e9,maxEnergy=0,peak=0;
    p->command=0;
    for(int j=0;j<loops;j++){
        p->monitor.visible=(j%2==0);
        if(j%15==0)check(p->capture.start());
        double energy=0;
        for(int k=0;k<n;k+=block){
            float* in=x.data()+k;buses[0].channelBuffers32=&in;
            check(p->process(d)==kResultOk);++calls;
            for(float v:samples){
                check(std::isfinite(v));energy+=double(v)*v;peak=std::max(peak,std::abs(double(v)));
            }
        }
        if(j%15==0){check(p->capture.phase==Capture::Done&&p->capture.snapshot.samples==5*rate);++scans;}
        check(energy>0&&p->status==0&&p->autoProfile&&p->getLatencySamples()==127);
        minEnergy=std::min(minEnergy,energy);maxEnergy=std::max(maxEnergy,energy);
    }
    check(calls==1350000&&peak<1.0);
    std::cout<<"PASS 30 minutes of audio processed offline, one continuous 48 kHz mono stream, 64 frames.\n"
        <<calls<<" blocks, "<<loops<<" repetitions of first 8 seconds of Prism-DAW-60s.wav, "<<scans<<" five-second scans, alternating monitor tap.\n"
        <<"Every sample finite. Peak "<<peak<<", per-loop energy range "<<minEnergy<<" to "<<maxEnergy<<". Automatic profile active, delay 127. No device attached.\n";
}
