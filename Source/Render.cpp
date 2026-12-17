#include "Restore.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(int argc,char**argv){
    if(argc<3)return 1;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    int n=std::atoi(argv[1]),count=std::atoi(argv[2]);
    if(n<=0||n>4800000||count<=0)return 2;
    static Bank bank;
    for(int j=0;j<count;j++){
        Knobs k=defaults[0];
        if(fread(k.data(),4,27,stdin)!=27)return 3;
        k[NeuralVoice]=argc>4?std::atoi(argv[4])!=0:1;
        int mode=std::clamp(int(std::round(k[Mode]*3)),0,3);
        int delay=latencySamples[mode];
        std::vector<float> x(n+delay);
        if(fread(x.data(),4,n,stdin)!=size_t(n))return 4;
        bank.visit(mode,[&](auto& core){
            auto a=x.data();core.prepare(48000);core.clean.load({},false);
            if(argc>3){
                core.clean.learn();
                for(int offset=0;offset<2.2*48000;offset+=4096){
                    float noise[4096];auto p=noise;
                    for(int i=0;i<4096;i++)noise[i]=x[(offset+i)%std::min(96000,n)];
                    core.process(&p,&p,1,4096,k);
                }
                core.reset();
            }else core.clean.learn();
            core.process(&a,&a,1,n+delay,k);
        });
        if(fwrite(x.data()+delay,4,n,stdout)!=size_t(n))return 5;
    }
}
