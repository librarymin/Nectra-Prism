#include "Restore.h"
#include <vector>
#include <iostream>
#include <chrono>
#include <random>
#include <algorithm>
int main(){
    static ProcessorDSP<0> engine;
    engine.prepare(48000);
    std::mt19937 g(1984);
    std::normal_distribution<float> r(0,.025);
    std::vector<float>x(48000*12);
    for(float& f:x)f=r(g);
    for(int on:{0,1}){
        Knobs k=defaults[0];k[Focus]=.75;k[Tail]=.68;k[NeuralVoice]=on;
        engine.reset();
        std::vector<double> us;us.reserve(x.size()/64);
        float out[64]{};float *b=out;double checksum=0;
        using Clock=std::chrono::steady_clock;
        for(size_t i=0;i<x.size();i+=64){
            float* a=x.data()+i;
            auto start=Clock::now();
            engine.process(&a,&b,1,64,k);
            us.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
            checksum+=double(out[0])*out[0];
        }
        if(!(checksum>0))return 2;
        std::sort(us.begin(),us.end());
        std::cout<<(on?"Neural":"Classic")<<" Monitor, 48k mono / 64, 12s stationary synthetic noise. Microseconds per call, median "<<us[us.size()/2]<<" p99 "<<us[us.size()*99/100]<<" max "<<us.back()<<" >1333us "<<std::count_if(us.begin(),us.end(),[](double d){return d>1333.3333;})<<" of "<<us.size()<<"\n";
    }
}
