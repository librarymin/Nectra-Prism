// Exercise the actual VST3 processor path with its Discord defaults.
// Build once against each version using -I /path/to/Source -I /path/to/Source/vendor.
#define main earlierTests
#include <Checks.cpp>
#undef main
int main(int argc,char** argv){
 if(argc<3)return 1;
 int sr=std::atoi(argv[1]),count=std::atoi(argv[2]);
 check((sr==44100||sr==48000||sr==96000)&&count>0&&count<=100);
 for(int j=0;j<count;j++){
    auto p=std::make_unique<Processor>();
    mono(*p,sr);
    unsigned n,train;check(std::fread(&n,4,1,stdin)==1&&std::fread(&train,4,1,stdin)==1);
    check(n>0&&n<sr*90&&train<=1);
    V src(n);check(std::fread(src.data(),4,n,stdin)==n);
    check(p->mode()==0&&p->getLatencySamples()==127);
    auto out=render(*p,src,64,train!=0);
    if(train)check(p->status==1);
    check(std::fwrite(out.data()+127,4,n,stdout)==n);
 }
}
