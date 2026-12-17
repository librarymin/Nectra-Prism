#include "Chain.h"
static Chain chain;static Route route;
static ProcessorDSP<0> mon;
static ProcessorDSP<1> balanced;
static ProcessorDSP<2> high;
static ProcessorDSP<3> ultra;
static Knobs settings;
static float io[2][4096];
static int quality=2;
template<class F> static auto visit(F f){
 switch(quality){
 case 0:return f(mon);
 case 1:return f(balanced);
 case 3:return f(ultra);
 default:return f(high);
 }
}
#define API(n) extern "C" __attribute__((export_name(#n)))
API(setChain) int setChain(unsigned value){if(!Route{value}.valid())return 0;route.bits=value;return 1;}
API(startDSP) void startDSP(int sr,int mode){quality=mode;if(route.bits){chain.prepare(sr);chain.reset(mode);}visit([&](auto& core){core.prepare(sr);core.clean.load({},false);});}
API(voiceMode) void voiceMode(int on){settings[NeuralVoice]=on?1:0;}
API(knobs) float* knobs(){return settings.data();}
API(bufferAt) float* bufferAt(int ch){return io[ch];}
API(learn) void learn(){visit([](auto& core){core.clean.learn();});}
API(rewindDSP) int rewindDSP(){if(route.bits)chain.reset(quality);return visit([](auto& core){core.reset();return int(core.clean.valid);});}
API(delay) int delay(){return route.latency(quality);}
API(processDSP) void processDSP(int n,int ch){
 if(n<1||n>4096||ch<1||ch>2)return;
 float* p[2]={io[0],io[1]};
 visit([&](auto& core){if(route.bits)chain.process(core,quality,route,p,p,ch,n,settings);else core.process(p,p,ch,n,settings);});
}

#include "Assistant.h"
static Analyzer analyzer;
static float reportOut[48];
API(beginAnalysis) void beginAnalysis(int sr,int channels){analyzer.start(sr,channels);}
API(scanBlock) void scanBlock(int n){
    if(n<=0||n>4096)return;
    float *p[]={io[0],io[1]};analyzer.push(p,n);
}
API(recommend) float* recommend(int task,int power){
    auto r=analyzer.report();auto plan=Proposal::make(r,task,power);
    for(int j=0;j<27;j++)reportOut[j]=plan.k[j];
    reportOut[27]=plan.k[NeuralVoice];
    float facts[]={float(plan.route.bits),float(plan.latency()),float(plan.count),float(r.valid()),
        r.seconds(),r.peak,r.floor,r.loud,float(r.hum),float(r.clicks),float(r.flat),float(r.bursts),
        float(r.harsh),float(r.boom),float(plan.noise),float(plan.desk),float(r.windows)};
    std::copy_n(facts,17,reportOut+28);
    return reportOut;
}
