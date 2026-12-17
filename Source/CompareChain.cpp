// Process a mono float32 stream with the same native VST3 path as the UI.
#define main earlierTests
#include "Checks.cpp"
#undef main
int main(int argc,char** argv){
    if(argc!=3)return 1;
    std::ifstream f(argv[1],std::ios::binary);
    Preset k{};f.read((char*)&k,sizeof(k));check(validPreset(k,f.gcount()));
    auto host=std::make_unique<Processor>();
    for(int i=0;i<=Mode;i++)host->setParamNormalized(i,k.v[i]);
    host->setParamNormalized(NeuralVoice,k.v[27]);host->applyRoute({k.route});
    mono(*host,48000);
    const int n=std::atoi(argv[2]);check(n>0&&n<=4800000);
    V v(n);check(std::fread(v.data(),4,n,stdin)==size_t(n));
    auto out=render(*host,v,64);
    check(std::fwrite(out.data()+host->getLatencySamples(),4,n,stdout)==size_t(n));
}
