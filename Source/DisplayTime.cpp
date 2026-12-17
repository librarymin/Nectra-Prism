// Use after extracting the previous struct Spectrum into Spectrum018.h (see BUILD.md).
#include "Plugin.cpp"
#include <chrono>
#include <iostream>
#include <fstream>
#include "Panel.h"
#define Spectrum Legacy
#include "Spectrum018.h"
#undef Spectrum
template<class Graph> double bench(Graph& g,Monitor& m){
    using C=std::chrono::steady_clock;
    std::vector<double> times;
    for(int k=1;k<=1100;k++){
        m.head=k*1920;
        auto a=C::now();g.update(m,48000);double dt=std::chrono::duration<double,std::micro>(C::now()-a).count();
        if(k>100)times.push_back(dt);
    }
    std::sort(times.begin(),times.end());return times[500];
}
int main(int argc,char** argv){
    Monitor m;std::ifstream f(argv[1],std::ios::binary);f.seekg(44+3*48000*2);
    for(int i=0;i<4096;i++){short x;if(!f.read((char*)&x,2))return 1;m.push(x/32768.f,x/32768.f);}
    for(int k=0;k<6;k++){
        Legacy a;Spectrum b;double x,y;
        if(k%2){y=bench(b,m);x=bench(a,m);}else{x=bench(a,m);y=bench(b,m);}
        float err=0;
        for(int c=0;c<2;c++)for(int j=0;j<320;j++)err=std::max(err,std::abs(a.level[c][j]-b.level[c][j]));
        std::cout<<"Spectrum update, 1000 frames median us, 0.18 "<<x<<" 0.19 "<<y<<" max final dB diff "<<err<<std::endl;
        if(err>1.e-4)return 2;
    }
}
