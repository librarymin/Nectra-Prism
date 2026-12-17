// Minimal dynamic VST3 host for a headless Windows or Linux integration check.
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <cmath>
#include <algorithm>
#include <chrono>
#include <vector>
#include <cstdint>
#include "pluginterfaces/gui/iplugview.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace Steinberg;
using namespace Steinberg::Vst;
#define check(c) do {if(!(c))throw std::runtime_error("Failed check: " #c);}while(0)
int test(int argc,char** argv){
#ifdef _WIN32
 wchar_t path[32768]{};
 auto size=GetModuleFileNameW(nullptr,path,32768);
 check(size>0&&size<32768);
 std::wstring full(path);
 full=full.substr(0,full.find_last_of(L"\\/")+1)+L"NectraPrism.vst3\\Contents\\x86_64-win\\NectraPrism.vst3";
 HMODULE module=LoadLibraryExW(full.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!module){std::cerr<<"Could not load bundle. Extract the entire ZIP first. Windows error "<<GetLastError()<<"\n";return 2;}
 auto entry=(bool(*)())GetProcAddress(module,"InitDll");
 auto factory=(IPluginFactory*(*)())GetProcAddress(module,"GetPluginFactory");
 auto leave=(bool(*)())GetProcAddress(module,"ExitDll");
 check(entry&&factory&&leave&&entry());
#else
 check(argc==2);
 auto module=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
 if(!module){std::cerr<<dlerror()<<"\n";return 2;}
 auto entry=(bool(*)(void*))dlsym(module,"ModuleEntry");
 auto factory=(IPluginFactory*(*)())dlsym(module,"GetPluginFactory");
 auto leave=(bool(*)())dlsym(module,"ModuleExit");
 check(entry&&factory&&leave&&entry(module));
#endif
 auto f=factory();PClassInfo info{};check(f&&f->countClasses()==1&&f->getClassInfo(0,&info)==kResultOk);
 check(std::string(info.name).find("Nectra Prism")==0);
 IComponent* c=nullptr;IAudioProcessor* dsp=nullptr;IEditController* ctrl=nullptr;
 check(f->createInstance(info.cid,IComponent_iid,(void**)&c)==kResultOk);
 check(c->initialize(nullptr)==kResultOk);
 check(c->queryInterface(IAudioProcessor_iid,(void**)&dsp)==kResultOk);
 check(c->queryInterface(IEditController_iid,(void**)&ctrl)==kResultOk);
 check(ctrl->getParameterCount()==32);
 for(int i=0;i<32;i++){ParameterInfo param{};check(ctrl->getParameterInfo(i,param)==kResultOk);check(param.id==unsigned(i));}
 int delays[]={127,702,1278,4350};
 for(int mode=0;mode<4;mode++)for(int nc:{1,2}){
  int delay=delays[mode];
  check(ctrl->setParamNormalized(26,mode/3.)==kResultOk);
  SpeakerArrangement sa=nc==1?SpeakerArr::kMono:SpeakerArr::kStereo;
  check(dsp->setBusArrangements(&sa,1,&sa,1)==kResultOk);
  ProcessSetup setup{kRealtime,kSample32,64,48000};
  check(dsp->setupProcessing(setup)==kResultOk);check(dsp->getLatencySamples()==unsigned(delay));
  check(c->setActive(1)==kResultOk);check(dsp->setProcessing(1)==kResultOk);
  float x[64]{},y[64]{},*channels[]={x,y};AudioBusBuffers bus;
  bus.numChannels=nc;bus.channelBuffers32=channels;
  ProcessData data;data.numSamples=64;data.numInputs=data.numOutputs=1;data.inputs=data.outputs=&bus;data.symbolicSampleSize=kSample32;
  float peak=0;
  for(int j=0;j<32;j++)check(ctrl->setParamNormalized(j,j==26?mode/3.:j==2?1.:0.)==kResultOk);
  int measured=-1;
  for(int block=0;block<90;++block){
    for(int j=0;j<64;j++)x[j]=y[j]=(!block&&!j)?.7f:0;
    check(dsp->process(data)==kResultOk);
    for(int j=0;j<64;j++)if(std::abs(x[j])>.001f){check(measured==-1);measured=64*block+j;}
  }
  check(measured==delay);
  for(int j=0;j<32;j++){ParameterInfo param{};ctrl->getParameterInfo(j,param);ctrl->setParamNormalized(j,j==26?mode/3.:param.defaultNormalizedValue);}
  for(int block=0;block<800;block++){
   for(int i=0;i<64;i++)x[i]=y[i]=.23f*std::sin((64*block+i)*.061f);
   check(dsp->process(data)==kResultOk);
   for(int i=0;i<64;i++){check(std::isfinite(x[i]));peak=std::max(peak,std::abs(x[i]));if(nc==2)check(x[i]==y[i]);}
  }
  check(peak>.1f&&peak<.5f);
  check(dsp->setProcessing(0)==kResultOk);check(c->setActive(0)==kResultOk);
  std::cout<<info.name<<" module "<<nc<<" ch, 48 kHz / 64 frames, 32 parameters, "<<delay<<" delay, output peak "<<peak<<" OK\n";
 }
 // Exercise actual callbacks through the loaded module, without a sound card.
 for(int j=0;j<32;j++){
  ParameterInfo param{};check(ctrl->getParameterInfo(j,param)==kResultOk);
  check(ctrl->setParamNormalized(j,param.defaultNormalizedValue)==kResultOk);
 }
 std::cout<<"Discord Monitor, 48 kHz mono. Synthetic noise and bursts, no audio device. Times in us.\n";
 for(int block:{32,64,128}){
  SpeakerArrangement sa=SpeakerArr::kMono;
  check(dsp->setBusArrangements(&sa,1,&sa,1)==kResultOk);
  ProcessSetup setup{kRealtime,kSample32,block,48000};
  check(dsp->setupProcessing(setup)==kResultOk&&dsp->getLatencySamples()==127);
  check(c->setActive(1)==kResultOk);check(dsp->setProcessing(1)==kResultOk);
  float samples[128]{},*inPlace=samples;AudioBusBuffers bus{};bus.numChannels=1;bus.channelBuffers32=&inPlace;
  ProcessData data;data.numSamples=block;data.numInputs=data.numOutputs=1;
  data.inputs=data.outputs=&bus;data.symbolicSampleSize=kSample32;
  const int iterations=48000*16/block;
  std::vector<double> times;times.reserve(iterations);
  uint32_t seed=83;double energy=0;
  for(int i=-48000/block;i<iterations;i++){
   for(int k=0;k<block;k++){
    seed=seed*1664525u+1013904223u;
    samples[k]=(float(seed>>8)/8388608.f-1.f)*.04f+((seed&4095u)==0?.32f:0.f);
   }
   auto start=std::chrono::steady_clock::now();auto code=dsp->process(data);
   double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
   check(code==kResultOk);
   if(i>=0)times.push_back(us);
   for(int k=0;k<block;k++){check(std::isfinite(samples[k]));energy+=samples[k]*samples[k];}
  }
  check(energy>1);std::sort(times.begin(),times.end());
  double limit=1e6*block/48000;
  auto late=std::count_if(times.begin(),times.end(),[&](double t){return t>limit;});
  std::cout<<"Block "<<block<<"  median "<<times[iterations/2]<<"  p99 "<<times[iterations*99/100]
           <<"  max "<<times.back()<<"  budget "<<limit<<"  over "<<late<<"/"<<iterations<<(late?"  WARN":"")<<std::endl;
  check(dsp->setProcessing(0)==kResultOk&&c->setActive(0)==kResultOk);
 }
#ifdef _WIN32
 // A hidden parent exercises the HWND adapter without needing a DAW.
 HWND host=CreateWindowExW(0,L"STATIC",L"PrismCheck",WS_POPUP,0,0,2000,1500,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 check(host);
 for(int j=0;j<3;j++){
  auto* view=ctrl->createView(ViewType::kEditor);check(view);
  check(view->attached(host,kPlatformTypeHWND)==kResultOk&&view->canResize()==kResultTrue);
  for(int width:{736,920,1380,1840}){
   ViewRect wanted(0,0,width,694*width/920),actual;
   check(view->checkSizeConstraint(&wanted)==kResultOk&&view->onSize(&wanted)==kResultOk);
   check(view->getSize(&actual)==kResultOk&&actual.getWidth()==width&&actual.getHeight()==wanted.getHeight());
   HWND child=GetWindow(host,GW_CHILD);check(child);
   InvalidateRect(child,nullptr,FALSE);SendMessageW(child,WM_PAINT,0,0);
  }
  check(view->removed()==kResultOk);view->release();check(!GetWindow(host,GW_CHILD));
 }
 DestroyWindow(host);std::cout<<"Hidden HWND editor attach, resize, paint dispatch and detach completed.\n";
#endif
 dsp->release();ctrl->release();c->terminate();c->release();f->release();check(leave());
#ifdef _WIN32
 FreeLibrary(module);
#else
 dlclose(module);
#endif
 std::cout<<"Functional checks passed. Review timing warnings separately. Visual quality, audio devices and DAW integration require manual checks.\n";
 return 0;
}
int main(int argc,char** argv){
 int code=1;
 try{code=test(argc,argv);}catch(const std::exception& e){std::cerr<<e.what()<<"\n";}
#ifdef _WIN32
 if(argc==1){std::cout<<"Press Enter to close.\n";std::cin.get();}
#endif
 return code;
}
