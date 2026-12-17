#define main oldChecks
#include "Checks.cpp"
#undef main
float rms(const V& x,int lo,int hi){double v=0;for(int i=lo;i<hi;i++)v+=double(x[i])*x[i];return std::sqrt(v/(hi-lo));}
int main(){
 for(int sr:{44100,48000,96000})for(int mode:{0,1,2,3}){
   auto p=std::make_unique<Processor>();p->setParamNormalized(Mode,mode/3.);mono(*p,sr);
   for(int i=0;i<num;i++)if(i!=Mode)p->param[i]=0;
   p->param[Mix]=1;p->param[Background]=.6;p->param[Adaptive]=1;
   V noise(7*sr);std::mt19937 gen(111);std::normal_distribution<float> g(0,.002f);for(float& x:noise)x=g(gen);
   Memory before;check(p->getState(&before)==kResultOk);
   auto a=render(*p,noise,64);int d=p->getLatencySamples();check(p->autoProfile&&p->status==0);
   Memory after;check(p->getState(&after)==kResultOk&&before.bytes==after.bytes);
   double reduction=20*std::log10(rms(noise,5*sr,6*sr)/rms(a,5*sr+d,6*sr+d));std::cout<<"Reduction "<<sr<<" "<<mode<<" "<<reduction<<std::endl;check(reduction>1.0&&reduction<7.5);
   auto b=render(*p,noise,127);check(a==b);
   p->param[Adaptive]=0;auto c=render(*p,noise,64);check(!p->autoProfile&&error(noise,c,d)<1e-6);
   p->param[Adaptive]=1;V zero(2*sr);auto z=render(*p,zero,64);check(!p->autoProfile&&rms(z,0,z.size())==0);
   V tone(5*sr);for(int i=0;i<int(tone.size());i++)tone[i]=.003f*std::sin(6.283185307179586*1000*i/sr);
   auto t=render(*p,tone,64);check(!p->autoProfile&&error(tone,t,d)<1e-6);
   render(*p,noise,64,true);check(p->status==1&&!p->autoProfile);
   std::cout<<sr<<" mode "<<mode<<" latency "<<d<<" automatic attenuation "<<reduction<<" dB; block invariance, no project profile persistence, adaptive off, silence, tone and manual learn PASS\n";
 }
}
